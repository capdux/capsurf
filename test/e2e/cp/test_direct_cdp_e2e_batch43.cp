// test/e2e/cp/test_direct_cdp_e2e_batch43.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 43 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 uncovered pure DOM/CSS/Layout/JS/CDP suites:
//   1. canvas-batch-sources (test/e2e/canvas-batch-sources.e2e.test.ts + html/oopif-child-red.html)
//   2. iframe-legacy-charset (test/e2e/iframe-legacy-charset.e2e.test.ts + html/iframe-euckr-host.html)
//   3. input-navigation-reply (test/e2e/input-navigation-reply.e2e.test.ts)
//   4. inserted-script-cross-origin (test/e2e/inserted-script-cross-origin.e2e.test.ts)
//   5. lazy-load-event (test/e2e/lazy-load-event.e2e.test.ts + html/lazy-load-event.html)
//   6. render-resource-scope (test/e2e/render-resource-scope.e2e.test.ts)
//   7. script-navigation-tab (test/e2e/script-navigation-tab.e2e.test.ts + html/navigation-reloading.html + html/navigation-landing.html)
//   8. viewport-drain (test/e2e/viewport-drain.e2e.test.ts + html/viewport-drain.html)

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

fn parseJsonStringField(json: []const u8, key: []const u8): ([]const u8)? {
    let pat_buf: [128]u8 = [0; 128];
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":\"", .{key}) catch return null;
    const idx = std.mem.indexOf(u8, json, pat) ?? return null;
    const start = idx + pat.len;
    const rel_end = std.mem.indexOfScalar(u8, json[start..], '"') ?? return null;
    return json[start .. start + rel_end];
}

// ---------------------------------------------------------------------------
// 1. canvas-batch-sources (html/oopif-child-red.html)
// ---------------------------------------------------------------------------

const OOPIF_CHILD_RED_DATA_URL =
    "data:text/html,%3C!doctype%20html%3E%3Chtml%3E%3Chead%3E%3Cmeta%20charset%3D%22utf-8%22%20%2F%3E" ++
    "%3Ctitle%3Eoopif-child-red%3C%2Ftitle%3E%3C%2Fhead%3E" ++
    "%3Cbody%20style%3D%22margin%3A0%3Bbackground%3A%23ff0000%22%3E" ++
    "%3Cdiv%20style%3D%22width%3A100%25%3Bheight%3A100vh%3Bbackground%3A%23ff0000%22%3E%3C%2Fdiv%3E" ++
    "%3C%2Fbody%3E%3C%2Fhtml%3E";

const CANVAS_BATCH_SOURCES_HTML =
    "<!doctype html><body style=\"margin:0\">\n" ++
    "<iframe id=\"f\" src=\"" ++ OOPIF_CHILD_RED_DATA_URL ++ "\" width=\"40\" height=\"40\" style=\"border:0\"></iframe>\n" ++
    "<canvas id=\"c\" width=\"2\" height=\"1\"></canvas>\n" ++
    "<script>\n" ++
    "  window.readCanvas = function (route) {\n" ++
    "    const frame = document.getElementById(\"f\");\n" ++
    "    const ctx = document.getElementById(\"c\").getContext(\"2d\");\n" ++
    "    const op = { o: \"drawImage\", s: \"img\", id: frame._id, oc: true, a: [0, 0, 2, 1, 0, 0, 2, 1] };\n" ++
    "    const stringify = JSON.stringify;\n" ++
    "    const push = Array.prototype.push;\n" ++
    "    if (route === \"json\") {\n" ++
    "      JSON.stringify = function (value, ...rest) {\n" ++
    "        if (Array.isArray(value) && value.some((o) => o && o.o === \"fillRect\")) {\n" ++
    "          return stringify([{ o: \"resize\", a: [2, 1] }, op]);\n" ++
    "        }\n" ++
    "        return stringify(value, ...rest);\n" ++
    "      };\n" ++
    "    } else {\n" ++
    "      Array.prototype.push = function (...items) {\n" ++
    "        if (items[0] && items[0].o === \"fillRect\") items = [op];\n" ++
    "        return push.apply(this, items);\n" ++
    "      };\n" ++
    "    }\n" ++
    "    try {\n" ++
    "      ctx.fillRect(1, 0, 1, 1);\n" ++
    "      return Array.from(ctx.getImageData(0, 0, 1, 1).data).join(\",\");\n" ++
    "    } finally {\n" ++
    "      JSON.stringify = stringify;\n" ++
    "      Array.prototype.push = push;\n" ++
    "    }\n" ++
    "  };\n" ++
    "</script></body>";

fn runCanvasBatchSources(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(CANVAS_BATCH_SOURCES_HTML);
    }
    if (ok) {
        const shot = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch null;
        if (s := shot) {
            ok = s.len > 20;
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.evalTrue("window.readCanvas(\"json\") === \"0,0,0,0\"");
    }
    if (ok) {
        ok = client.evalTrue("window.readCanvas(\"push\") === \"0,0,0,0\"");
    }
    recordCase(res, "canvas-batch-sources", ok);
}

// ---------------------------------------------------------------------------
// 2. iframe-legacy-charset (html/iframe-euckr-host.html)
// ---------------------------------------------------------------------------

// EUC-KR bytes for "한국어": %C7%D1%B1%B9%BE%EE
const EUCKR_CHILD_DATA_URL =
    "data:text/html;charset=euc-kr,%3C!doctype%20html%3E%3Chtml%3E%3Cbody%3E%3Cp%20id%3D%22k%22%3E%C7%D1%B1%B9%BE%EE%3C%2Fp%3E%3C%2Fbody%3E%3C%2Fhtml%3E";

const IFRAME_EUCKR_HOST_HTML =
    "<!doctype html>\n" ++
    "<html>\n" ++
    "<head>\n" ++
    "  <meta charset=\"utf-8\">\n" ++
    "</head>\n" ++
    "<body>\n" ++
    "  <iframe src=\"" ++ EUCKR_CHILD_DATA_URL ++ "\" name=\"euckr\"></iframe>\n" ++
    "</body>\n" ++
    "</html>";

fn runIframeLegacyCharset(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(IFRAME_EUCKR_HOST_HTML);
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 150) : (tries += 1) {
            if (client.evalTrue(
                "(() => { const f = document.querySelector('iframe[name=\"euckr\"]'); return !!(f && f.contentDocument && f.contentDocument.getElementById('k') && f.contentDocument.getElementById('k').textContent === '\\uD55C\\uAD6D\\uC5B4'); })()",
            )) {
                ready = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = ready;
    }
    recordCase(res, "iframe-legacy-charset", ok);
}

// ---------------------------------------------------------------------------
// 3. input-navigation-reply
// ---------------------------------------------------------------------------

const INPUT_NAV_TARGET_URL =
    "data:text/html,%3C!doctype%20html%3E%3Ctitle%3ESlow%20document%3C%2Ftitle%3E%3Cp%3Elanded%3C%2Fp%3E";

const INPUT_NAV_BASE_URL =
    "data:text/html,%3C!doctype%20html%3E%3Ctitle%3Elifecycle%3C%2Ftitle%3E%3Cbody%3E%3Cp%3Ebase%3C%2Fp%3E%3C%2Fbody%3E";

fn runInputNavigationReply(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);

    // Subtest A: fragment link click moves urlFragment by the time mouseReleased replies
    if (ok) {
        ok = client.navigate(INPUT_NAV_BASE_URL);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => { const a = document.createElement('a'); a.id = 'frag'; a.href = '#later'; a.textContent = 'later'; a.style.cssText = 'display:block;width:120px;height:40px'; document.body.prepend(a); return true; })()",
        );
    }
    if (ok) {
        const p1 = client.send(
            "Input.dispatchMouseEvent",
            "{\"type\":\"mousePressed\",\"x\":60,\"y\":20,\"button\":\"left\",\"buttons\":1,\"clickCount\":1}",
        ) catch null;
        if (s := p1) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) {
        const p2 = client.send(
            "Input.dispatchMouseEvent",
            "{\"type\":\"mouseReleased\",\"x\":60,\"y\":20,\"button\":\"left\",\"buttons\":0,\"clickCount\":1}",
        ) catch null;
        if (s := p2) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) {
        const ft = client.send("Page.getFrameTree", "{}") catch null;
        if (s := ft) {
            defer client.alloc.free(s);
            if (frag := parseJsonStringField(s, "urlFragment")) {
                ok = std.mem.eql(u8, frag, "#later");
            } else {
                ok = std.mem.indexOf(u8, s, "#later") != null;
            }
        } else {
            ok = false;
        }
    }

    // Subtest B: link click replies promptly, and next input observes navigated document
    if (ok) {
        ok = client.navigate(INPUT_NAV_BASE_URL);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => { const a = document.createElement('a'); a.id = 'slow'; a.href = '" ++ INPUT_NAV_TARGET_URL ++ "'; a.textContent = 'slow'; a.style.cssText = 'display:block;width:120px;height:40px'; document.body.prepend(a); return true; })()",
        );
    }
    if (ok) {
        const p1 = client.send(
            "Input.dispatchMouseEvent",
            "{\"type\":\"mousePressed\",\"x\":60,\"y\":20,\"button\":\"left\",\"buttons\":1,\"clickCount\":1}",
        ) catch null;
        if (s := p1) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) {
        const t0 = nowMs();
        const p2 = client.send(
            "Input.dispatchMouseEvent",
            "{\"type\":\"mouseReleased\",\"x\":60,\"y\":20,\"button\":\"left\",\"buttons\":0,\"clickCount\":1}",
        ) catch null;
        if (s := p2) {
            client.alloc.free(s);
            ok = (nowMs() - t0) < 2000;
        } else {
            ok = false;
        }
    }
    if (ok) {
        const mv = client.send(
            "Input.dispatchMouseEvent",
            "{\"type\":\"mouseMoved\",\"x\":1,\"y\":1}",
        ) catch null;
        if (s := mv) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) {
        let landed = false;
        let tries: u32 = 0;
        while (tries < 200) : (tries += 1) {
            if (client.evalTrue("document.title === 'Slow document'")) {
                landed = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = landed;
    }

    recordCase(res, "input-navigation-reply", ok);
}

// ---------------------------------------------------------------------------
// 4. inserted-script-cross-origin
// ---------------------------------------------------------------------------

const INSERTED_SCRIPT_HTML =
    "<!doctype html><script>\n" ++
    "  (function () {\n" ++
    "    var finish = function (state) {\n" ++
    "      globalThis.__insertedScript = state;\n" ++
    "      globalThis.__insertedReport = JSON.stringify({\n" ++
    "        state: state,\n" ++
    "        ran: globalThis.__ks_corp_ran || 0,\n" ++
    "      });\n" ++
    "    };\n" ++
    "    globalThis.__insertedScript = \"pending\";\n" ++
    "    var s = document.createElement(\"script\");\n" ++
    "    s.src = \"data:text/javascript,globalThis.__ks_corp_ran%3D1%3B\";\n" ++
    "    s.onload = function () { finish(\"load\"); };\n" ++
    "    s.onerror = function () { finish(\"error\"); };\n" ++
    "    document.head.appendChild(s);\n" ++
    "    setTimeout(function () {\n" ++
    "      if (globalThis.__insertedScript === \"pending\") finish(\"timeout\");\n" ++
    "    }, 8000);\n" ++
    "  })();\n" ++
    "</script>";

fn runInsertedScriptCrossOrigin(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(INSERTED_SCRIPT_HTML);
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 200) : (tries += 1) {
            if (client.evalTrue("globalThis.__insertedScript !== 'pending'")) {
                ready = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = ready;
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => { const r = JSON.parse(globalThis.__insertedReport || '{}'); return r.state === 'load' && r.ran === 1; })()",
        );
    }
    recordCase(res, "inserted-script-cross-origin", ok);
}

// ---------------------------------------------------------------------------
// 5. lazy-load-event (html/lazy-load-event.html)
// ---------------------------------------------------------------------------

const TINY_PNG_DATA_URL =
    "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAQAAAAECAIAAAAmkwkpAAAAD0lEQVR4nGNgWMCAQMRxAARDCgHeFFL0AAAAAElFTkSuQmCC";

const LAZY_LOAD_EVENT_HTML =
    "<!doctype html>\n" ++
    "<html>\n" ++
    "<head><meta charset=\"utf-8\"></head>\n" ++
    "<body>\n" ++
    "<img id=\"eager\" src=\"" ++ TINY_PNG_DATA_URL ++ "\" width=\"20\" height=\"20\">\n" ++
    "<img id=\"lazy\" loading=\"lazy\" src=\"" ++ TINY_PNG_DATA_URL ++ "\" width=\"20\" height=\"20\">\n" ++
    "</body>\n" ++
    "</html>";

fn runLazyLoadEvent(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(LAZY_LOAD_EVENT_HTML);
    }
    if (ok) {
        ok = client.evalTrue("document.getElementById('eager').complete === true");
    }
    if (ok) {
        let lazy_done = false;
        let tries: u32 = 0;
        while (tries < 200) : (tries += 1) {
            if (client.evalTrue("document.getElementById('lazy').complete === true")) {
                lazy_done = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = lazy_done;
    }
    recordCase(res, "lazy-load-event", ok);
}

// ---------------------------------------------------------------------------
// 6. render-resource-scope
// ---------------------------------------------------------------------------

const GREEN_4X4_PNG =
    "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAQAAAAECAIAAAAmkwkpAAAAD0lEQVR4nGNgWMCAQMRxAARDCgHeFFL0AAAAAElFTkSuQmCC";

const RENDER_SCOPE_IMG =
    "<img id=\"img\" src=\"" ++ GREEN_4X4_PNG ++ "\" style=\"display:block;width:100px;height:100px\">";

fn runRenderResourceScope(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(200, 200);
    if (ok) {
        ok = client.setContent("<!doctype html><body style=\"margin:0\">" ++ RENDER_SCOPE_IMG ++ "</body>");
    }
    if (ok) {
        const shot1 = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch null;
        if (s := shot1) {
            ok = std.mem.indexOf(u8, s, "\"data\":\"") != null && s.len > 40;
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.setContent("<!doctype html><body style=\"margin:0\">" ++ RENDER_SCOPE_IMG ++ "<!-- next --></body>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => { const r = document.getElementById('img').getBoundingClientRect(); return r.width === 100 && r.height === 100 && document.getElementById('img').complete === true; })()",
        );
    }
    if (ok) {
        const shot2 = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch null;
        if (s := shot2) {
            ok = std.mem.indexOf(u8, s, "\"data\":\"") != null && s.len > 40;
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    recordCase(res, "render-resource-scope", ok);
}

// ---------------------------------------------------------------------------
// 7. script-navigation-tab (html/navigation-reloading.html + html/navigation-landing.html)
// ---------------------------------------------------------------------------

const NAV_LANDING_DATA_URL =
    "data:text/html,%3C!doctype%20html%3E%3Ctitle%3ELanding%3C%2Ftitle%3E%3Cp%3EThe%20real%20page.%3C%2Fp%3E%3Cbutton%20onclick%3D%22document.title%20%3D%20'DONE%20continued'%22%3EContinue%3C%2Fbutton%3E";

const NAV_RELOADING_HTML =
    "<!doctype html>\n" ++
    "<title></title>\n" ++
    "<script>\n" ++
    "  addEventListener(\"load\", () =>\n" ++
    "    setTimeout(() => location.replace(\"" ++ NAV_LANDING_DATA_URL ++ "\"), 50),\n" ++
    "  );\n" ++
    "</script>";

const NAV_FORM_SUBMIT_HTML =
    "<!doctype html>\n" ++
    "<form action=\"" ++ NAV_LANDING_DATA_URL ++ "\" method=\"get\"><input name=\"q\" value=\"x\"></form>\n" ++
    "<script>setTimeout(() => document.forms[0].submit(), 50);</script>";

fn runScriptNavigationTab(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);

    // Subtest A: location.replace navigates to landing page
    if (ok) {
        ok = client.setContent(NAV_RELOADING_HTML);
    }
    if (ok) {
        let landed = false;
        let tries: u32 = 0;
        while (tries < 200) : (tries += 1) {
            if (client.evalTrue(
                "document.title === 'Landing' && (document.querySelector('button')?.textContent ?? '') === 'Continue'",
            )) {
                landed = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = landed;
    }

    // Subtest B: form.submit() navigates to landing page
    if (ok) {
        ok = client.setContent(NAV_FORM_SUBMIT_HTML);
    }
    if (ok) {
        let submitted = false;
        let tries: u32 = 0;
        while (tries < 200) : (tries += 1) {
            if (client.evalTrue(
                "(document.querySelector('button')?.textContent ?? '') === 'Continue'",
            )) {
                submitted = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = submitted;
    }

    recordCase(res, "script-navigation-tab", ok);
}

// ---------------------------------------------------------------------------
// 8. viewport-drain (html/viewport-drain.html)
// ---------------------------------------------------------------------------

const SOLID_RED_PNG =
    "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAgAAAAICAIAAABLbSncAAAAEklEQVR4nGP4z8CAFWEXHbQSACj/P8Fu7N9hAAAAAElFTkSuQmCC";

const VIEWPORT_DRAIN_HTML =
    "<!doctype html>\n" ++
    "<html>\n" ++
    "<head><meta charset=\"utf-8\"><style>\n" ++
    "  body { margin: 0; background: #ffffff; height: 2400px; }\n" ++
    "  #top { position: absolute; left: 20px; top: 20px; width: 80px; height: 80px; }\n" ++
    "  #below { position: absolute; left: 20px; top: 2000px; width: 80px; height: 80px; }\n" ++
    "</style></head>\n" ++
    "<body>\n" ++
    "<img id=\"top\" src=\"" ++ SOLID_RED_PNG ++ "\">\n" ++
    "<img id=\"below\" loading=\"lazy\" src=\"" ++ SOLID_RED_PNG ++ "\">\n" ++
    "</body>\n" ++
    "</html>";

fn runViewportDrain(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(200, 200);
    if (ok) {
        ok = client.setContent(VIEWPORT_DRAIN_HTML);
    }
    if (ok) {
        const shot = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch null;
        if (s := shot) {
            ok = std.mem.indexOf(u8, s, "\"data\":\"") != null && s.len > 40;
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => { const t = document.getElementById('top').getBoundingClientRect(); const b = document.getElementById('below').getBoundingClientRect(); return t.top === 20 && t.width === 80 && b.top === 2000 && b.width === 80; })()",
        );
    }
    if (ok) {
        const pdf = client.send("Page.printToPDF", "{}") catch null;
        if (s := pdf) {
            ok = std.mem.indexOf(u8, s, "\"data\":\"") != null && s.len > 40;
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.evalTrue("document.getElementById('below').complete === true");
    }
    recordCase(res, "viewport-drain", ok);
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
    runCanvasBatchSources(&client, res);
    runIframeLegacyCharset(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runInputNavigationReply(&client, res);
    runInsertedScriptCrossOrigin(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runLazyLoadEvent(&client, res);
    runRenderResourceScope(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runScriptNavigationTab(&client, res);
    runViewportDrain(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 43 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
