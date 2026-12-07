// test/e2e/cp/test_direct_cdp_e2e_batch56.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 56 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 demo suites:
//   1. hello (test/e2e/demo/hello.e2e.test.ts)
//   2. images-demo (test/e2e/demo/images-demo.e2e.test.ts)
//   3. inline-bidi-direction (test/e2e/demo/inline-bidi-direction.e2e.test.ts)
//   4. inline-bidi-isolation (test/e2e/demo/inline-bidi-isolation.e2e.test.ts)
//   5. location-mutate-probe (test/e2e/demo/location-mutate-probe.e2e.test.ts)
//   6. mc-conformance (test/e2e/demo/mc-conformance.e2e.test.ts)
//   7. module-init-shim-demo (test/e2e/demo/module-init-shim-demo.e2e.test.ts)
//   8. mouse-events-demo (test/e2e/demo/mouse-events-demo.e2e.test.ts)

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

fn extractJsonString(json: []const u8, key: []const u8): ([]const u8)? {
    let pat_buf: [128]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":\"", .{key}) catch return null;
    const pos = std.mem.indexOf(u8, json, pat) ?? return null;
    const start = pos + pat.len;
    let i = start;
    while (i < json.len) : (i += 1) {
        if (json[i] == '\\') {
            i += 1;
            continue;
        }
        if (json[i] == '"') {
            return json[start..i];
        }
    }
    return null;
}

fn extractJsonNumber(json: []const u8, key: []const u8): (f64)? {
    let pat_buf: [128]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":", .{key}) catch return null;
    let pos_opt = std.mem.indexOf(u8, json, pat);
    let pat_len = pat.len;
    if (pos_opt == null) {
        const esc_pat = std.fmt.bufPrint(&pat_buf, "\\\"{s}\\\":", .{key}) catch return null;
        pos_opt = std.mem.indexOf(u8, json, esc_pat);
        pat_len = esc_pat.len;
    }
    const pos = pos_opt ?? return null;
    let i = pos + pat_len;
    while (i < json.len && (json[i] == ' ' || json[i] == '\t')) : (i += 1) {}
    if (i >= json.len) return null;
    const start = i;
    while (i < json.len) : (i += 1) {
        const c = json[i];
        if ((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.' || c == 'e' || c == 'E') {
            continue;
        }
        break;
    }
    if (i == start) return null;
    return std.fmt.parseFloat(f64, json[start..i]) catch null;
}

fn extractJsonInt(json: []const u8, key_prefix: []const u8): i64? {
    const idx_opt = std.mem.indexOf(u8, json, key_prefix);
    let idx: usize = 0;
    if (v := idx_opt) {
        idx = v;
    } else {
        return null;
    }
    let i = idx + key_prefix.len;
    while (i < json.len && (json[i] == ' ' || json[i] == '\t')) : (i += 1) {}
    if (i >= json.len) return null;
    let neg = false;
    if (json[i] == '-') {
        neg = true;
        i += 1;
    }
    if (i >= json.len || json[i] < '0' || json[i] > '9') return null;
    let val: i64 = 0;
    while (i < json.len && json[i] >= '0' && json[i] <= '9') : (i += 1) {
        val = val * 10 + @as(i64, json[i] - '0');
    }
    return if (neg) -val else val;
}

fn decodeBase64Png(alloc: std.mem.Allocator, b64: []const u8): ([]u8)? {
    const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64) catch return null;
    const out = alloc.alloc(u8, dec_len) catch return null;
    std.base64.standard.Decoder.decode(out, b64) catch {
        alloc.free(out);
        return null;
    };
    return out;
}

fn captureScreenshotPng(client: *DirectCdpClient, alloc: std.mem.Allocator): ([]u8)? {
    const res = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch return null;
    defer client.alloc.free(res);
    const b64 = extractJsonString(res, "data") ?? return null;
    return decodeBase64Png(alloc, b64);
}

fn captureScreenshotPngClipped(client: *DirectCdpClient, alloc: std.mem.Allocator, x: f64, y: f64, w: f64, h: f64): ([]u8)? {
    let buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(
        &buf,
        "{{\"format\":\"png\",\"clip\":{{\"x\":{d:.2},\"y\":{d:.2},\"width\":{d:.2},\"height\":{d:.2}}}}}",
        .{ x, y, w, h },
    ) catch return null;
    const res = client.send("Page.captureScreenshot", params) catch return null;
    defer client.alloc.free(res);
    const b64 = extractJsonString(res, "data") ?? return null;
    return decodeBase64Png(alloc, b64);
}

struct BoxRect {
    x: f64,
    y: f64,
    width: f64,
    height: f64,
}

fn evalBoxRect(client: *DirectCdpClient, id: []const u8): BoxRect? {
    let expr_buf: [256]u8 = undefined;
    const expr = std.fmt.bufPrint(
        &expr_buf,
        "(() => {{ const r = document.getElementById('{s}').getBoundingClientRect(); return JSON.stringify({{x:r.x,y:r.y,width:r.width,height:r.height}}); }})()",
        .{id},
    ) catch return null;
    const res = client.eval(expr) catch return null;
    defer client.alloc.free(res);
    if (std.mem.indexOf(u8, res, "\"exceptionDetails\"") != null) return null;
    const json_str = extractJsonString(res, "value") ?? return null;
    const x = extractJsonNumber(json_str, "x") ?? return null;
    const y = extractJsonNumber(json_str, "y") ?? return null;
    const w = extractJsonNumber(json_str, "width") ?? return null;
    const h = extractJsonNumber(json_str, "height") ?? return null;
    return BoxRect{ x: x, y: y, width: w, height: h };
}

fn navigateDataBase64(client: *DirectCdpClient, html: []const u8): bool {
    const enc_len = std.base64.standard.Encoder.calcSize(html.len);
    const prefix = "data:text/html;base64,";
    const buf = client.alloc.alloc(u8, prefix.len + enc_len) catch return false;
    defer client.alloc.free(buf);
    std.mem.copyForwards(u8, buf[0..prefix.len], prefix);
    * = std.base64.standard.Encoder.encode(buf[prefix.len..], html);
    return client.navigate(buf);
}

// ---------------------------------------------------------------------------
// 1. hello (test/e2e/demo/hello.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runHello(client: *DirectCdpClient, res: *SuiteResult) {
    const target = "https://example.com/__fixtures/inline-script.html";
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.navigate(target);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const target = 'https://example.com/__fixtures/inline-script.html';\n" ++
            "  const origin = new URL(target).origin;\n" ++
            "  const u = location.href;\n" ++
            "  return u.startsWith(target) || u.startsWith(origin);\n" ++
            "})()",
        );
    }
    recordCase(res, "hello", ok);
}

// ---------------------------------------------------------------------------
// 2. images-demo (test/e2e/demo/images-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runImagesDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.navigate("https://example.com/__fixtures/inline-script.html");
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const red8 = 'iVBORw0KGgoAAAANSUhEUgAAAAgAAAAICAIAAABLbSncAAAAEklEQVR4nGP4z8CAFWEXHbQSACj/P8Fu7N9hAAAAAElFTkSuQmCC';\n" ++
            "  document.body.innerHTML =\n" ++
            "    \"<div id='wrapper' style=\\\"padding:20px;background:white\\\">\" +\n" ++
            "    \"<img id='data-img' width='64' height='64' src='data:image/png;base64,\" + red8 + \"'>\" +\n" ++
            "    \"<div id='bg' style=\\\"width:64px;height:64px;background-image:url(data:image/png;base64,\" + red8 + \");background-size:64px 64px;background-repeat:no-repeat\\\"></div>\" +\n" ++
            "    \"<img id='dyn-img' width='64' height='64'>\" +\n" ++
            "    \"</div>\";\n" ++
            "  setTimeout(() => {\n" ++
            "    const dyn = document.getElementById('dyn-img');\n" ++
            "    if (dyn) dyn.src = 'data:image/png;base64,' + red8;\n" ++
            "  }, 50);\n" ++
            "  await new Promise((r) => setTimeout(r, 120));\n" ++
            "  function rectOf(id) {\n" ++
            "    const el = document.getElementById(id);\n" ++
            "    if (!el) return null;\n" ++
            "    const r = el.getBoundingClientRect();\n" ++
            "    return { x: Math.round(r.left), y: Math.round(r.top), w: Math.round(r.width), h: Math.round(r.height) };\n" ++
            "  }\n" ++
            "  const pData = rectOf('data-img');\n" ++
            "  const pBg = rectOf('bg');\n" ++
            "  const pDyn = rectOf('dyn-img');\n" ++
            "  window.__img_probe = { dataImg: pData, bg: pBg, dynImg: pDyn };\n" ++
            "  return !!(pData && pData.w === 64 && pData.h === 64 &&\n" ++
            "    pBg && pBg.w === 64 && pBg.h === 64 &&\n" ++
            "    pDyn && pDyn.w === 64 && pDyn.h === 64);\n" ++
            "})()",
        );
    }
    if (ok) {
        if (shot := captureScreenshotPng(client, client.alloc)) {
            if (shot.len == 0) ok = false;
            client.alloc.free(shot);
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const probe = window.__img_probe;\n" ++
            "  function elAt(rect) {\n" ++
            "    const cx = rect.x + Math.floor(rect.w / 2);\n" ++
            "    const cy = rect.y + Math.floor(rect.h / 2);\n" ++
            "    const el = document.elementFromPoint(cx, cy);\n" ++
            "    return el ? { tag: el.tagName, id: el.id } : null;\n" ++
            "  }\n" ++
            "  const sData = elAt(probe.dataImg);\n" ++
            "  const sBg = elAt(probe.bg);\n" ++
            "  const sDyn = elAt(probe.dynImg);\n" ++
            "  return !!(sData && sData.id === 'data-img' &&\n" ++
            "    sBg && sBg.id === 'bg' &&\n" ++
            "    sDyn && sDyn.id === 'dyn-img');\n" ++
            "})()",
        );
    }
    recordCase(res, "images-demo", ok);
}

// ---------------------------------------------------------------------------
// 3. inline-bidi-direction (test/e2e/demo/inline-bidi-direction.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runInlineBidiDirection(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><body>\n" ++
            "  <div id=\"ltr\" dir=\"ltr\" style=\"font-size:32px;width:300px;text-align:left;margin:0\">!123@</div>\n" ++
            "  <div id=\"rtl\" dir=\"rtl\" style=\"font-size:32px;width:300px;text-align:left;margin:0\">!123@</div>\n" ++
            "  <pre id=\"auto\" dir=\"auto\" style=\"font-size:32px;width:300px;text-align:left;margin:0\">!123@\n" ++
            "&#x200F;!123@</pre>\n" ++
            "  <pre id=\"ctl\" dir=\"ltr\" style=\"font-size:32px;width:300px;text-align:left;margin:0\">!123@\n" ++
            "&#x200F;!123@</pre>\n" ++
            "  <div dir=\"rtl\" id=\"wrapA\" style=\"position:absolute;left:0;top:300px\">\n" ++
            "    <div id=\"scan\" dir=\"auto\" style=\"font-size:32px;width:300px;text-align:left;margin:0\"><span dir=\"rtl\">&#x200F;</span>!123@</div>\n" ++
            "  </div>\n" ++
            "  <div dir=\"rtl\" id=\"wrapB\" style=\"position:absolute;left:0;top:300px;visibility:hidden\">\n" ++
            "    <div id=\"scanctl\" dir=\"ltr\" style=\"font-size:32px;width:300px;text-align:left;margin:0\"><span dir=\"rtl\">&#x200F;</span>!123@</div>\n" ++
            "  </div>\n" ++
            "</body></html>",
        );
    }

    let shot_ltr: ([]u8)? = null;
    let shot_rtl: ([]u8)? = null;
    let shot_auto: ([]u8)? = null;
    let shot_ctl: ([]u8)? = null;
    let shot_scan: ([]u8)? = null;
    let shot_scan_ctl: ([]u8)? = null;
    let shot_scan_rtl: ([]u8)? = null;

    defer {
        if (b := shot_ltr) client.alloc.free(b);
        if (b := shot_rtl) client.alloc.free(b);
        if (b := shot_auto) client.alloc.free(b);
        if (b := shot_ctl) client.alloc.free(b);
        if (b := shot_scan) client.alloc.free(b);
        if (b := shot_scan_ctl) client.alloc.free(b);
        if (b := shot_scan_rtl) client.alloc.free(b);
    }

    if (ok) {
        if (box := evalBoxRect(client, "ltr")) {
            shot_ltr = captureScreenshotPngClipped(client, client.alloc, box.x, box.y, box.width, box.height);
        }
        if (box := evalBoxRect(client, "rtl")) {
            shot_rtl = captureScreenshotPngClipped(client, client.alloc, box.x, box.y, box.width, box.height);
        }
        if (box := evalBoxRect(client, "auto")) {
            shot_auto = captureScreenshotPngClipped(client, client.alloc, box.x, box.y, box.width, box.height);
        }
        if (box := evalBoxRect(client, "ctl")) {
            shot_ctl = captureScreenshotPngClipped(client, client.alloc, box.x, box.y, box.width, box.height);
        }

        if (s_ltr := shot_ltr) {
            if (s_rtl := shot_rtl) {
                if (std.mem.eql(u8, s_ltr, s_rtl)) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }

        if (ok) {
            if (s_auto := shot_auto) {
                if (s_ctl := shot_ctl) {
                    if (std.mem.eql(u8, s_auto, s_ctl)) ok = false;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
    }

    if (ok) {
        shot_scan = captureScreenshotPng(client, client.alloc);
        if (shot_scan == null) ok = false;
    }

    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  document.getElementById('wrapA').style.visibility = 'hidden';\n" ++
            "  document.getElementById('wrapB').style.visibility = 'visible';\n" ++
            "  return true;\n" ++
            "})()",
        );
    }

    if (ok) {
        shot_scan_ctl = captureScreenshotPng(client, client.alloc);
        if (s1 := shot_scan) {
            if (s2 := shot_scan_ctl) {
                if (!std.mem.eql(u8, s1, s2)) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  document.getElementById('wrapA').style.visibility = 'visible';\n" ++
            "  document.getElementById('wrapB').style.visibility = 'hidden';\n" ++
            "  document.getElementById('scan').innerHTML = '\\u200F!123@';\n" ++
            "  return true;\n" ++
            "})()",
        );
    }

    if (ok) {
        shot_scan_rtl = captureScreenshotPng(client, client.alloc);
        if (s1 := shot_scan) {
            if (s3 := shot_scan_rtl) {
                if (std.mem.eql(u8, s1, s3)) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    recordCase(res, "inline-bidi-direction", ok);
}

// ---------------------------------------------------------------------------
// 4. inline-bidi-isolation (test/e2e/demo/inline-bidi-isolation.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runInlineBidiIsolation(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><body>\n" ++
            "  <div id=\"wrapA\" style=\"position:absolute;left:0;top:0\">\n" ++
            "    <div style=\"font-size:32px;width:300px;text-align:left;margin:0\"><span dir=\"rtl\">&#x200F;</span>!123@</div>\n" ++
            "  </div>\n" ++
            "  <div id=\"wrapB\" style=\"position:absolute;left:0;top:0;visibility:hidden\">\n" ++
            "    <div style=\"font-size:32px;width:300px;text-align:left;margin:0\">!123@</div>\n" ++
            "  </div>\n" ++
            "  <div id=\"wrapC\" style=\"position:absolute;left:0;top:0;visibility:hidden\">\n" ++
            "    <div style=\"font-size:32px;width:300px;text-align:left;margin:0\"><span>&#x200F;</span>!123@</div>\n" ++
            "  </div>\n" ++
            "  <div id=\"bdo\" style=\"position:absolute;left:0;top:100px\">\n" ++
            "    <div style=\"font-size:32px;width:300px;text-align:left;margin:0\"><bdo dir=\"rtl\">abc</bdo></div>\n" ++
            "  </div>\n" ++
            "  <div id=\"plain\" style=\"position:absolute;left:0;top:200px\">\n" ++
            "    <div style=\"font-size:32px;width:300px;text-align:left;margin:0\">abc</div>\n" ++
            "  </div>\n" ++
            "</body></html>",
        );
    }

    let shot_isolated: ([]u8)? = null;
    let shot_bare: ([]u8)? = null;
    let shot_leaky: ([]u8)? = null;
    let shot_bdo: ([]u8)? = null;
    let shot_plain: ([]u8)? = null;

    defer {
        if (b := shot_isolated) client.alloc.free(b);
        if (b := shot_bare) client.alloc.free(b);
        if (b := shot_leaky) client.alloc.free(b);
        if (b := shot_bdo) client.alloc.free(b);
        if (b := shot_plain) client.alloc.free(b);
    }

    if (ok) {
        shot_isolated = captureScreenshotPng(client, client.alloc);
        if (shot_isolated == null) ok = false;
    }

    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  for (const w of ['wrapA', 'wrapB', 'wrapC']) {\n" ++
            "    document.getElementById(w).style.visibility = w === 'wrapB' ? 'visible' : 'hidden';\n" ++
            "  }\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    if (ok) {
        shot_bare = captureScreenshotPng(client, client.alloc);
        if (shot_bare == null) ok = false;
    }

    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  for (const w of ['wrapA', 'wrapB', 'wrapC']) {\n" ++
            "    document.getElementById(w).style.visibility = w === 'wrapC' ? 'visible' : 'hidden';\n" ++
            "  }\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    if (ok) {
        shot_leaky = captureScreenshotPng(client, client.alloc);
        if (shot_leaky == null) ok = false;
    }

    if (ok) {
        if (s_iso := shot_isolated) {
            if (s_bare := shot_bare) {
                if (!std.mem.eql(u8, s_iso, s_bare)) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    if (ok) {
        if (s_leaky := shot_leaky) {
            if (s_bare := shot_bare) {
                if (std.mem.eql(u8, s_leaky, s_bare)) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    if (ok) {
        if (box := evalBoxRect(client, "bdo")) {
            shot_bdo = captureScreenshotPngClipped(client, client.alloc, box.x, box.y, 300.0, box.height);
        }
        if (box := evalBoxRect(client, "plain")) {
            shot_plain = captureScreenshotPngClipped(client, client.alloc, box.x, box.y, 300.0, box.height);
        }
        if (s_bdo := shot_bdo) {
            if (s_plain := shot_plain) {
                if (std.mem.eql(u8, s_bdo, s_plain)) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    recordCase(res, "inline-bidi-isolation", ok);
}

// ---------------------------------------------------------------------------
// 5. location-mutate-probe (test/e2e/demo/location-mutate-probe.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runLocationMutateProbe(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.navigate("https://ks.invalid/__fixtures/lifecycle.html");
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  let assignmentThrew = null;\n" ++
            "  let assignThrew = null;\n" ++
            "  let hrefThrew = null;\n" ++
            "  window.addEventListener('hashchange', (event) => {\n" ++
            "    document.documentElement.setAttribute('data-location-mutate-event', event.type);\n" ++
            "  }, { once: true });\n" ++
            "  try { location.hash = '/foo'; } catch (e) { assignmentThrew = e && e.message ? e.message : String(e); }\n" ++
            "  const afterHash = location.hash;\n" ++
            "  try { location.hash = '#bar'; } catch {}\n" ++
            "  const afterHashWithPrefix = location.hash;\n" ++
            "  try { location.assign('#baz'); } catch (e) { assignThrew = e && e.message ? e.message : String(e); }\n" ++
            "  const afterAssign = location.hash;\n" ++
            "  try { location.href = location.href.split('#')[0] + '#qux'; } catch (e) { hrefThrew = e && e.message ? e.message : String(e); }\n" ++
            "  const afterHrefSet = location.hash;\n" ++
            "  const deadline = Date.now() + 5000;\n" ++
            "  while (document.documentElement.getAttribute('data-location-mutate-event') !== 'hashchange' && Date.now() < deadline) {\n" ++
            "    await new Promise((r) => setTimeout(r, 10));\n" ++
            "  }\n" ++
            "  const observedHashchange = document.documentElement.getAttribute('data-location-mutate-event');\n" ++
            "  return assignmentThrew === null &&\n" ++
            "    afterHash === '#/foo' &&\n" ++
            "    observedHashchange === 'hashchange' &&\n" ++
            "    afterHashWithPrefix === '#bar' &&\n" ++
            "    assignThrew === null &&\n" ++
            "    afterAssign === '#baz' &&\n" ++
            "    hrefThrew === null &&\n" ++
            "    afterHrefSet === '#qux';\n" ++
            "})()",
        );
    }
    recordCase(res, "location-mutate-probe", ok);
}

// ---------------------------------------------------------------------------
// 6. mc-conformance (test/e2e/demo/mc-conformance.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runMcConformance(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<title>mc-conformance</title>\n" ++
            "<script>\n" ++
            "(function () {\n" ++
            "  var R = {};\n" ++
            "  (function(){ var mc=new MessageChannel(); mc.port2.postMessage(\"buffered\"); mc.port1.onmessage=function(e){R.buffering=e.data;}; })();\n" ++
            "  (function(){ var mc=new MessageChannel(); var got=null; mc.port1.addEventListener(\"message\",function(e){got=e.data;}); mc.port2.postMessage(\"x\");\n" ++
            "    setTimeout(function(){ R.beforeStart=(got===null?\"null\":String(got)); mc.port1.start(); setTimeout(function(){ R.afterStart=String(got); },30); },30); })();\n" ++
            "  (function(){ var mc=new MessageChannel(); mc.port1.onmessage=function(e){R.clone=(e.data&&e.data.n);}; var o={n:1}; mc.port2.postMessage(o); o.n=999; })();\n" ++
            "  (function(){ var mc=new MessageChannel(); var s=[]; mc.port1.onmessage=function(e){s.push(e.data); R.fifo=s.join(\",\");}; for(var i=0;i<5;i++) mc.port2.postMessage(i); })();\n" ++
            "  (function(){ var mc=new MessageChannel(); var sync=true; mc.port1.onmessage=function(){sync=false; R.asyncAfter=true;}; mc.port2.postMessage(\"t\"); R.asyncImmediate=sync; })();\n" ++
            "  (function(){ var mc=new MessageChannel(); mc.port1.onmessage=function(e){R.closeGot=e.data;}; mc.port1.close(); mc.port2.postMessage(\"ac\"); setTimeout(function(){ R.closeOk=(R.closeGot===undefined); },40); })();\n" ++
            "  (function(){ var mc=new MessageChannel(); try{ mc.port2.postMessage(function(){}); R.cloneErr=\"no-throw\"; }catch(e){ R.cloneErr=e.name; } })();\n" ++
            "  (function(){ var mc=new MessageChannel(); try{ mc.port2.postMessage(null,[mc.port2]); R.xferErr=\"no-throw\"; }catch(e){ R.xferErr=e.name; } })();\n" ++
            "  (function(){ var mc=new MessageChannel(); mc.port1.addEventListener(\"message\",function(e){R.addEL=e.data;}); mc.port1.start(); mc.port2.postMessage(\"el\"); })();\n" ++
            "  (function(){ try { var mc=new MessageChannel(); mc.port1.onmessage=function(e){R.xferRecvLen=e.data.byteLength;}; var ab=new ArrayBuffer(8); mc.port2.postMessage(ab,[ab]); R.xferSrcDetached=(ab.byteLength===0); } catch(e){ R.xferThrew=e.name+\":\"+e.message.slice(0,40); } })();\n" ++
            "  (function(){ var mc=new MessageChannel(); R.isMP=(mc.port1 instanceof MessagePort); R.isET=(mc.port1 instanceof EventTarget);\n" ++
            "    R.impl=(typeof mc.port1._enqueue===\"function\"?\"shim\":\"native\"); try { R.ctor=String(MessageChannel).replace(/\\s+/g,\" \").slice(0,40); } catch(e){} })();\n" ++
            "  var __deadline = Date.now() + 8000;\n" ++
            "  (function report(){\n" ++
            "    var pending = R.beforeStart===undefined || R.afterStart===undefined || R.closeOk===undefined;\n" ++
            "    if (pending && Date.now() < __deadline) { setTimeout(report, 25); return; }\n" ++
            "    try { document.title=\"MC:\"+JSON.stringify(R); } catch(e){ document.title=\"MCERR:\"+e.message; }\n" ++
            "  })();\n" ++
            "})();\n" ++
            "</script>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const deadline = Date.now() + 10000;\n" ++
            "  while (!document.title.startsWith('MC:') && !document.title.startsWith('MCERR:') && Date.now() < deadline) {\n" ++
            "    await new Promise((r) => setTimeout(r, 25));\n" ++
            "  }\n" ++
            "  if (!document.title.startsWith('MC:')) return false;\n" ++
            "  const r = JSON.parse(document.title.slice(3));\n" ++
            "  return (r.impl === 'native' || r.impl === 'shim') &&\n" ++
            "    r.buffering === 'buffered' &&\n" ++
            "    r.beforeStart === 'null' &&\n" ++
            "    r.afterStart === 'x' &&\n" ++
            "    r.clone === 1 &&\n" ++
            "    r.fifo === '0,1,2,3,4' &&\n" ++
            "    r.asyncImmediate === true &&\n" ++
            "    r.asyncAfter === true &&\n" ++
            "    r.closeOk === true &&\n" ++
            "    r.cloneErr === 'DataCloneError' &&\n" ++
            "    r.xferErr === 'DataCloneError' &&\n" ++
            "    r.addEL === 'el' &&\n" ++
            "    r.xferRecvLen === 8 &&\n" ++
            "    r.xferSrcDetached === true &&\n" ++
            "    r.isMP === true;\n" ++
            "})()",
        );
    }
    recordCase(res, "mc-conformance", ok);
}

// ---------------------------------------------------------------------------
// 7. module-init-shim-demo (test/e2e/demo/module-init-shim-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runModuleInitShimDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);

    // Fixture A: classic <script> + setTimeout at top
    if (ok) {
        ok = navigateDataBase64(
            client,
            "<!doctype html><html><body>\n" ++
            "<script>\n" ++
            "  try {\n" ++
            "    setTimeout(() => { window.__a_fired = true; }, 0);\n" ++
            "    window.__a_threw = false;\n" ++
            "  } catch (e) {\n" ++
            "    window.__a_threw = true;\n" ++
            "    window.__a_err = e.name + ': ' + e.message;\n" ++
            "  }\n" ++
            "  function helperA() { return 42; }\n" ++
            "</script>\n" ++
            "<script>\n" ++
            "  try {\n" ++
            "    window.__a_helper_visible = (typeof helperA === 'function');\n" ++
            "    window.__a_helper_result = (typeof helperA === 'function') ? helperA() : null;\n" ++
            "  } catch (e) {\n" ++
            "    window.__a_helper_err = e.name + ': ' + e.message;\n" ++
            "  }\n" ++
            "</script>\n" ++
            "</body></html>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  await new Promise((r) => setTimeout(r, 50));\n" ++
            "  return window.__a_threw === false &&\n" ++
            "    window.__a_helper_visible === true &&\n" ++
            "    window.__a_helper_result === 42 &&\n" ++
            "    window.__a_fired === true;\n" ++
            "})()",
        );
    }

    // Fixture B: <script type=module> + setTimeout at top
    if (ok) {
        ok = navigateDataBase64(
            client,
            "<!doctype html><html><body>\n" ++
            "<script type=\"module\">\n" ++
            "  try {\n" ++
            "    setTimeout(() => { window.__b_fired = true; }, 0);\n" ++
            "    window.__b_threw = false;\n" ++
            "  } catch (e) {\n" ++
            "    window.__b_threw = true;\n" ++
            "    window.__b_err = e.name + ': ' + e.message;\n" ++
            "  }\n" ++
            "</script>\n" ++
            "</body></html>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  await new Promise((r) => setTimeout(r, 50));\n" ++
            "  return window.__b_threw === false && window.__b_fired === true;\n" ++
            "})()",
        );
    }

    // Fixture C: <script type=module> + fetch at top (no await)
    if (ok) {
        ok = navigateDataBase64(
            client,
            "<!doctype html><html><body>\n" ++
            "<script type=\"module\">\n" ++
            "  try {\n" ++
            "    const p = fetch('/', { method: 'GET' });\n" ++
            "    window.__c_threw_sync = false;\n" ++
            "    window.__c_promise_pending = (p && typeof p.then === 'function');\n" ++
            "    p.then(\n" ++
            "      (r) => { window.__c_settled = 'resolved:' + r.status; },\n" ++
            "      (e) => { window.__c_settled = 'rejected:' + e.name; },\n" ++
            "    );\n" ++
            "  } catch (e) {\n" ++
            "    window.__c_threw_sync = true;\n" ++
            "    window.__c_err = e.name + ': ' + e.message;\n" ++
            "  }\n" ++
            "</script>\n" ++
            "</body></html>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  await new Promise((r) => setTimeout(r, 200));\n" ++
            "  return window.__c_threw_sync === false &&\n" ++
            "    window.__c_promise_pending === true &&\n" ++
            "    typeof window.__c_settled === 'string';\n" ++
            "})()",
        );
    }

    // Fixture D: <script type=module> + setTimeout + clearTimeout
    if (ok) {
        ok = navigateDataBase64(
            client,
            "<!doctype html><html><body>\n" ++
            "<script type=\"module\">\n" ++
            "  try {\n" ++
            "    const id = setTimeout(() => { window.__d_fired = true; }, 0);\n" ++
            "    window.__d_id_type = typeof id;\n" ++
            "    clearTimeout(id);\n" ++
            "    window.__d_threw = false;\n" ++
            "  } catch (e) {\n" ++
            "    window.__d_threw = true;\n" ++
            "    window.__d_err = e.name + ': ' + e.message;\n" ++
            "  }\n" ++
            "</script>\n" ++
            "</body></html>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  await new Promise((r) => setTimeout(r, 100));\n" ++
            "  return window.__d_threw === false &&\n" ++
            "    window.__d_id_type === 'number' &&\n" ++
            "    window.__d_fired === undefined;\n" ++
            "})()",
        );
    }

    recordCase(res, "module-init-shim-demo", ok);
}

// ---------------------------------------------------------------------------
// 8. mouse-events-demo (test/e2e/demo/mouse-events-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runMouseEventsDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html>\n" ++
            "<html><head><meta charset=\"utf-8\"><title>mouse</title>\n" ++
            "<style>\n" ++
            "  body { margin: 0; padding: 24px; font-family: sans-serif; background: #fff; }\n" ++
            "  h1 { color: #c0392b; margin: 0 0 12px 0; font-size: 28px; }\n" ++
            "  button { display: block; padding: 12px 24px; margin: 16px 0;\n" ++
            "           background: #4a90e2; color: white; border: 0; font-size: 18px; }\n" ++
            "  #target { background: #50c878; }\n" ++
            "</style></head>\n" ++
            "<body>\n" ++
            "  <h1 id=\"hdr\">mouse target page</h1>\n" ++
            "  <button id=\"btn1\">first button</button>\n" ++
            "  <button id=\"target\">click me</button>\n" ++
            "  <button id=\"btn3\">third button</button>\n" ++
            "  <p id=\"status\">unclicked</p>\n" ++
            "  <script>\n" ++
            "    document.querySelector('#target').addEventListener('click', (e) => {\n" ++
            "      document.querySelector('#status').textContent =\n" ++
            "        'clicked at (' + e.clientX + ',' + e.clientY + ')';\n" ++
            "    });\n" ++
            "  </script>\n" ++
            "</body></html>",
        );
    }

    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const ids = ['hdr', 'btn1', 'target', 'btn3', 'status'];\n" ++
            "  const rects = {};\n" ++
            "  for (const id of ids) {\n" ++
            "    const r = document.querySelector('#' + id).getBoundingClientRect();\n" ++
            "    rects[id] = { x: r.x, y: r.y, width: r.width, height: r.height };\n" ++
            "    if (!(r.width > 0 && r.height > 0)) return false;\n" ++
            "  }\n" ++
            "  if (!(rects.hdr.y !== rects.btn1.y && rects.btn1.y !== rects.target.y && rects.target.y !== rects.btn3.y)) return false;\n" ++
            "  if (!(rects.hdr.x === rects.btn1.x && rects.btn1.x === rects.target.x)) return false;\n" ++
            "  const cx = rects.target.x + rects.target.width / 2;\n" ++
            "  const cy = rects.target.y + rects.target.height / 2;\n" ++
            "  const el = document.elementFromPoint(cx, cy);\n" ++
            "  if (!el || el.id !== 'target') return false;\n" ++
            "  window.__mouse_target_cx = cx;\n" ++
            "  window.__mouse_target_cy = cy;\n" ++
            "  return true;\n" ++
            "})()",
        );
    }

    let cx: f64 = 0.0;
    let cy: f64 = 0.0;
    if (ok) {
        if (box := evalBoxRect(client, "target")) {
            cx = box.x + box.width / 2.0;
            cy = box.y + box.height / 2.0;
            let click_buf: [256]u8 = undefined;
            const click_params = std.fmt.bufPrint(
                &click_buf,
                "{{\"type\":\"click\",\"x\":{d:.2},\"y\":{d:.2},\"button\":\"left\",\"clickCount\":1}}",
                .{ cx, cy },
            ) catch {
                ok = false;
                return;
            };
            const click_res = client.send("Input.dispatchMouseEvent", click_params) catch {
                ok = false;
                return;
            };
            client.alloc.free(click_res);
        } else {
            ok = false;
        }
    }

    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const deadline = Date.now() + 5000;\n" ++
            "  while (!(document.querySelector('#status').textContent || '').startsWith('clicked at (') && Date.now() < deadline) {\n" ++
            "    await new Promise((r) => setTimeout(r, 10));\n" ++
            "  }\n" ++
            "  return (document.querySelector('#status').textContent || '').startsWith('clicked at (');\n" ++
            "})()",
        );
    }

    let target_node_id: i64 = 0;
    if (ok) {
        const doc_res = client.send("DOM.getDocument", "{\"depth\":0}") catch null;
        if (d := doc_res) {
            defer client.alloc.free(d);
            if (root_id := extractJsonInt(d, "\"nodeId\":")) {
                let q_buf: [256]u8 = undefined;
                const q_params = std.fmt.bufPrint(
                    &q_buf,
                    "{{\"nodeId\":{d},\"selector\":\"#target\"}}",
                    .{root_id},
                ) catch "";
                if (q_params.len > 0) {
                    const q_res = client.send("DOM.querySelector", q_params) catch null;
                    if (qr := q_res) {
                        defer client.alloc.free(qr);
                        if (nid := extractJsonInt(qr, "\"nodeId\":")) {
                            target_node_id = nid;
                        }
                    }
                }
            }
        }
        if (target_node_id <= 0) ok = false;
    }

    if (ok) {
        let bm_buf: [128]u8 = undefined;
        const bm_params = std.fmt.bufPrint(&bm_buf, "{{\"nodeId\":{d}}}", .{target_node_id}) catch "";
        if (bm_params.len > 0) {
            const bm_res = client.send("DOM.getBoxModel", bm_params) catch null;
            if (bm := bm_res) {
                defer client.alloc.free(bm);
                if (content_pos := std.mem.indexOf(u8, bm, "\"content\":[")) {
                    const after = bm[content_pos + "\"content\":[".len ..];
                    if (end_pos := std.mem.indexOfScalar(u8, after, ']')) {
                        const arr_str = after[0..end_pos];
                        let coords: [8]f64 = [0.0; 8];
                        let idx: usize = 0;
                        let it = std.mem.splitScalar(u8, arr_str, ',');
                        while (tok := it.next()) {
                            if (idx < 8) {
                                const trimmed = std.mem.trim(u8, tok, " \t\r\n");
                                coords[idx] = std.fmt.parseFloat(f64, trimmed) catch 0.0;
                                idx += 1;
                            }
                        }
                        if (idx == 8) {
                            const bx = (coords[0] + coords[4]) / 2.0;
                            const by = (coords[1] + coords[5]) / 2.0;
                            if (@abs(bx - cx) >= 1.0 || @abs(by - cy) >= 1.0) {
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
        let loc_buf: [128]u8 = undefined;
        const loc_params = std.fmt.bufPrint(
            &loc_buf,
            "{{\"x\":{d:.2},\"y\":{d:.2}}}",
            .{ cx, cy },
        ) catch "";
        if (loc_params.len > 0) {
            const loc_res = client.send("DOM.getNodeForLocation", loc_params) catch null;
            if (lr := loc_res) {
                defer client.alloc.free(lr);
                if (loc_nid := extractJsonInt(lr, "\"nodeId\":")) {
                    if (loc_nid <= 0) ok = false;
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

    recordCase(res, "mouse-events-demo", ok);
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
    runHello(&client, res);
    runImagesDemo(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runInlineBidiDirection(&client, res);
    runInlineBidiIsolation(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runLocationMutateProbe(&client, res);
    runMcConformance(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runModuleInitShimDemo(&client, res);
    runMouseEventsDemo(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 56 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
