// test/unit/eval/test_wpt_native_runner.cp
// Unit tests for CapSurf Native In-Process WPT Runner Core

import { test, expect_eq } from "cap:test";
import {
    WptNativeRunner,
    WptFileReport,
    WptBatchSummary,
    WptSubtestResult,
} from "../../../src/eval/wpt_native_runner.cp";

fn main() {
    test("1. WPT in-process DOM queries, assert_equals, assert_true, assert_false", () => {
        const runner = WptNativeRunner.init();
        const html =
            "<!DOCTYPE html>\n" ++
            "<html>\n" ++
            "<head>\n" ++
            "  <title>DOM Query WPT</title>\n" ++
            "  <script src=\"/resources/testharness.js\"></script>\n" ++
            "  <script src=\"/resources/testharnessreport.js\"></script>\n" ++
            "</head>\n" ++
            "<body>\n" ++
            "  <div id=\"root\" class=\"box primary\">\n" ++
            "    <span class=\"item\">alpha</span>\n" ++
            "    <span class=\"item\">beta</span>\n" ++
            "  </div>\n" ++
            "  <script>\n" ++
            "    test(function() {\n" ++
            "      var root = document.getElementById('root');\n" ++
            "      assert_true(root !== null, 'root exists');\n" ++
            "      assert_equals(root.tagName, 'DIV');\n" ++
            "      assert_equals(root.getAttribute('class'), 'box primary');\n" ++
            "    }, 'getElementById and attributes');\n" ++
            "    test(function() {\n" ++
            "      var items = document.querySelectorAll('.item');\n" ++
            "      assert_equals(items.length, 2);\n" ++
            "      assert_equals(items[0].textContent, 'alpha');\n" ++
            "      assert_equals(items[1].textContent, 'beta');\n" ++
            "      assert_false(items.length === 0);\n" ++
            "    }, 'querySelectorAll items');\n" ++
            "    done();\n" ++
            "  </script>\n" ++
            "</body>\n" ++
            "</html>\n";

        let report = runner.runHtmlTest(std.heap.page_allocator, "dom/query.html", html) catch unreachable;
        defer report.deinit(std.heap.page_allocator);

        expect_eq(std.mem.eql(u8, report.file_path, "dom/query.html"), true);
        expect_eq(report.passed, true);
        expect_eq(report.subtests_passed, @as(u32, 2));
        expect_eq(report.subtests_failed, @as(u32, 0));
        expect_eq(report.subtests.items.len, @as(usize, 2));
        expect_eq(std.mem.eql(u8, report.subtests.items[0].name, "getElementById and attributes"), true);
        expect_eq(report.subtests.items[0].passed, true);
    });

    test("2. WPT assert_throws_js, assert_throws_dom, and promise_test", () => {
        const runner = WptNativeRunner.init();
        const html =
            "<!DOCTYPE html>\n" ++
            "<html><body>\n" ++
            "<script>\n" ++
            "  test(function() {\n" ++
            "    assert_throws_js(TypeError, function() {\n" ++
            "      null.foo();\n" ++
            "    }, 'null deref throws TypeError');\n" ++
            "  }, 'assert_throws_js passes on TypeError');\n" ++
            "  test(function() {\n" ++
            "    assert_throws_dom('SyntaxError', function() {\n" ++
            "      var e = new Error('bad selector');\n" ++
            "      e.name = 'SyntaxError';\n" ++
            "      throw e;\n" ++
            "    });\n" ++
            "    assert_throws_dom('NOT_FOUND_ERR', function() {\n" ++
            "      var e = new Error('not found');\n" ++
            "      e.name = 'NotFoundError';\n" ++
            "      throw e;\n" ++
            "    });\n" ++
            "    assert_throws_dom('NOT_FOUND_ERR', function() {\n" ++
            "      var e = new Error('not found code');\n" ++
            "      e.code = 8;\n" ++
            "      throw e;\n" ++
            "    });\n" ++
            "  }, 'assert_throws_dom passes on SyntaxError and legacy NOT_FOUND_ERR');\n" ++
            "  promise_test(function() {\n" ++
            "    return Promise.resolve(42).then(function(v) {\n" ++
            "      assert_equals(v, 42);\n" ++
            "    });\n" ++
            "  }, 'promise_test drains microtasks');\n" ++
            "</script>\n" ++
            "</body></html>\n";

        let report = runner.runHtmlTest(std.heap.page_allocator, "dom/throws_and_promise.html", html) catch unreachable;
        defer report.deinit(std.heap.page_allocator);

        expect_eq(report.passed, true);
        expect_eq(report.subtests_passed, @as(u32, 3));
        expect_eq(report.subtests_failed, @as(u32, 0));
    });

    test("3. WPT intentional failure detection and error reporting", () => {
        const runner = WptNativeRunner.init();
        const html =
            "<!DOCTYPE html>\n" ++
            "<html><body>\n" ++
            "<script>\n" ++
            "  test(function() {\n" ++
            "    assert_equals(1 + 1, 2);\n" ++
            "  }, 'passing subtest');\n" ++
            "  test(function() {\n" ++
            "    assert_equals(1 + 1, 3, 'math mismatch');\n" ++
            "  }, 'failing subtest');\n" ++
            "  test(function() {\n" ++
            "    assert_true(false, 'expected true');\n" ++
            "  }, 'second failing subtest');\n" ++
            "</script>\n" ++
            "</body></html>\n";

        let report = runner.runHtmlTest(std.heap.page_allocator, "dom/failing.html", html) catch unreachable;
        defer report.deinit(std.heap.page_allocator);

        expect_eq(report.passed, false);
        expect_eq(report.subtests_passed, @as(u32, 1));
        expect_eq(report.subtests_failed, @as(u32, 2));
        expect_eq(report.subtests.items.len, @as(usize, 3));
        expect_eq(report.subtests.items[0].passed, true);
        expect_eq(report.subtests.items[1].passed, false);
        expect_eq(report.subtests.items[1].message.len > 0, true);
        expect_eq(report.subtests.items[2].passed, false);
    });

    test("4. WPT batch execution and subtest aggregation", () => {
        const runner = WptNativeRunner.init();

        const html_a =
            "<!DOCTYPE html><html><body><div id='a'>hello</div><script>\n" ++
            "  test(function() { assert_equals(document.getElementById('a').textContent, 'hello'); }, 'a1');\n" ++
            "  test(function() { assert_true(true); }, 'a2');\n" ++
            "</script></body></html>";

        const html_b =
            "<!DOCTYPE html><html><body><script>\n" ++
            "  test(function() { assert_equals(2 * 3, 6); }, 'b1');\n" ++
            "  test(function() { assert_equals('x', 'y'); }, 'b2_fail');\n" ++
            "</script></body></html>";

        const html_c =
            "<!DOCTYPE html><html><body><p class='ok'>1</p><script>\n" ++
            "  test(function() { assert_equals(document.querySelector('.ok').tagName, 'P'); }, 'c1');\n" ++
            "  test(function() { assert_false(false); }, 'c2');\n" ++
            "  test(function() { assert_equals(10, 10); }, 'c3');\n" ++
            "</script></body></html>";

        const names: [3][]const u8 = [
            "batch/a.html",
            "batch/b.html",
            "batch/c.html",
        ];
        const htmls: [3][]const u8 = [
            html_a,
            html_b,
            html_c,
        ];

        const summary = runner.runBatch(std.heap.page_allocator, names[0..], htmls[0..]) catch unreachable;

        expect_eq(summary.files_total, @as(u32, 3));
        expect_eq(summary.files_passed, @as(u32, 2));
        expect_eq(summary.subtests_total, @as(u32, 7));
        expect_eq(summary.subtests_passed, @as(u32, 6));
    });

    test("5. WPT shim assertions, async_test, EventWatcher, format_value, and [id] globals", () => {
        const runner = WptNativeRunner.init();
        const html =
            "<!DOCTYPE html>\n" ++
            "<html><body>\n" ++
            "  <div id=\"targetDiv\">ok</div>\n" ++
            "  <button id=\"btn\">go</button>\n" ++
            "  <script>\n" ++
            "    test(function() {\n" ++
            "      assert_equals(targetDiv.textContent, 'ok');\n" ++
            "      assert_own_property({ a: 1 }, 'a');\n" ++
            "      assert_not_own_property({ a: 1 }, 'toString');\n" ++
            "      assert_throws_js(Error, function() { assert_not_own_property({ a: 1 }, 'a'); });\n" ++
            "      assert_equals(document.readyState, 'loading', 'initial readyState');\n" ++
            "      var dclState = null;\n" ++
            "      var loadState = null;\n" ++
            "      document.addEventListener('DOMContentLoaded', function() { dclState = document.readyState; });\n" ++
            "      window.addEventListener('load', function() { loadState = document.readyState; });\n" ++
            "      globalThis.__getReadyStates = function() { return [dclState, loadState]; };\n" ++
            "      assert_greater_than(5, 3);\n" ++
            "      assert_greater_than_equal(5, 5);\n" ++
            "      assert_less_than(2, 3);\n" ++
            "      assert_less_than_equal(3, 3);\n" ++
            "      assert_object_equals({ x: 1, y: { z: 2 } }, { x: 1, y: { z: 2 } });\n" ++
            "      assert_class_string([], 'Array');\n" ++
            "      var roObj = {};\n" ++
            "      Object.defineProperty(roObj, 'x', { value: 123, writable: false });\n" ++
            "      Object.defineProperty(roObj, 'g', { get: function() { return 456; } });\n" ++
            "      var rwObj = { y: 789 };\n" ++
            "      assert_readonly(roObj, 'x', 'non-writable data property');\n" ++
            "      assert_readonly(roObj, 'g', 'getter-only accessor property');\n" ++
            "      assert_throws_js(Error, function() { assert_readonly(rwObj, 'y', 'writable property'); });\n" ++
            "      assert_equals(rwObj.y, 789, 'writable property restored after assert_readonly failure');\n" ++
            "      assert_inherits(roObj, 'toString', 'inherited property');\n" ++
            "      assert_any(assert_equals, 'a', ['b', 'a'], 'assert_any matches second');\n" ++
            "      assert_equals(format_value(-0), '-0');\n" ++
            "      assert_equals(format_value([1, 'a']), '[1, \"a\"]');\n" ++
            "      assert_throws_js(Error, function() { assert_unreached('boom'); });\n" ++
            "    }, 'new assertions, format_value, and [id] global');\n" ++
            "    async_test(function(t) {\n" ++
            "      var cleaned = false;\n" ++
            "      t.add_cleanup(function() { cleaned = true; });\n" ++
            "      var fn = t.step_func_done(function(val) {\n" ++
            "        assert_equals(val, 99);\n" ++
            "      });\n" ++
            "      Promise.resolve(99).then(fn);\n" ++
            "    }, 'async_test with step_func_done');\n" ++
            "    var t2 = async_test('async_test manual done and on_event');\n" ++
            "    t2.step(function() {\n" ++
            "      on_event(btn, 'custom', t2.step_func_done(function(e) {\n" ++
            "        assert_equals(e.type, 'custom');\n" ++
            "      }));\n" ++
            "      btn.dispatchEvent(new Event('custom'));\n" ++
            "    });\n" ++
            "    promise_test(function(t) {\n" ++
            "      var watcher = new EventWatcher(t, btn, ['ping']);\n" ++
            "      var p = watcher.wait_for('ping');\n" ++
            "      btn.dispatchEvent(new Event('ping'));\n" ++
            "      return p.then(function(evt) {\n" ++
            "        assert_equals(evt.type, 'ping');\n" ++
            "      });\n" ++
            "    }, 'EventWatcher wait_for');\n" ++
            "    async_test(function(t) {\n" ++
            "      step_timeout(function() { throw new Error('ignored'); }, 0);\n" ++
            "      step_timeout(function(a, b) {\n" ++
            "        t.step(function() {\n" ++
            "          assert_equals(a + b, 7);\n" ++
            "          var rs = globalThis.__getReadyStates();\n" ++
            "          assert_equals(rs[0], 'interactive');\n" ++
            "          assert_equals(rs[1], 'complete');\n" ++
            "          t.done();\n" ++
            "        });\n" ++
            "      }, 0, 3, 4);\n" ++
            "    }, 'step_timeout args, exception guard, and readyState lifecycle');\n" ++
            "  </script>\n" ++
            "</body></html>\n";

        let report = runner.runHtmlTest(std.heap.page_allocator, "dom/shim_extended.html", html) catch unreachable;
        defer report.deinit(std.heap.page_allocator);

        expect_eq(report.passed, true);
        expect_eq(report.subtests_passed, @as(u32, 5));
        expect_eq(report.subtests_failed, @as(u32, 0));
    });

    test("6. WPT .window.html virtual file loads .window.js with META script", () => {
        const runner = WptNativeRunner.init();
        * = std.c.mkdir("temp", 0o755);
        * = std.c.mkdir("temp/wpt_virtual", 0o755);
        * = std.c.mkdir("temp/wpt_virtual/sub", 0o755);
        defer {
            * = std.c.unlink("temp/wpt_virtual/sub/helper.js");
            * = std.c.unlink("temp/wpt_virtual/sub/sample.window.js");
            * = std.c.rmdir("temp/wpt_virtual/sub");
            * = std.c.rmdir("temp/wpt_virtual");
        }

        const helper_code = "globalThis.__helperVal = 123;\n";
        const fd1: c_int = std.c.open("temp/wpt_virtual/sub/helper.js", .{ .ACCMODE = .WRONLY, .CREAT = true, .TRUNC = true }, @as(c_uint, 0o644));
        expect_eq(fd1 >= 0, true);
        * = std.c.write(fd1, helper_code.ptr, helper_code.len);
        * = std.c.close(fd1);

        const win_js =
            "// META: title=Virtual Window Test\n" ++
            "// META: script=helper.js\n" ++
            "test(function() {\n" ++
            "  assert_equals(globalThis.__helperVal, 123);\n" ++
            "}, 'loaded META script and window.js');\n";
        const fd2: c_int = std.c.open("temp/wpt_virtual/sub/sample.window.js", .{ .ACCMODE = .WRONLY, .CREAT = true, .TRUNC = true }, @as(c_uint, 0o644));
        expect_eq(fd2 >= 0, true);
        * = std.c.write(fd2, win_js.ptr, win_js.len);
        * = std.c.close(fd2);

        let report = runner.runWptFile(std.heap.page_allocator, "temp/wpt_virtual", "sub/sample.window.html") catch unreachable;
        defer report.deinit(std.heap.page_allocator);

        expect_eq(report.passed, true);
        expect_eq(report.subtests_passed, @as(u32, 1));
        expect_eq(report.subtests_failed, @as(u32, 0));
    });

    test("7. WPT XMLDocument, DOMImplementation, and document.createDocument", () => {
        const runner = WptNativeRunner.init();
        const html =
            "<!DOCTYPE html><html><body><script>\n" ++
            "  test(function() {\n" ++
            "    assert_equals(typeof XMLDocument, 'function');\n" ++
            "    assert_equals(typeof DOMImplementation, 'function');\n" ++
            "    assert_true(document.implementation.hasFeature());\n" ++
            "    var x1 = new XMLDocument();\n" ++
            "    assert_true(x1 instanceof XMLDocument, 'new XMLDocument instanceof XMLDocument');\n" ++
            "    assert_true(x1 instanceof Document, 'new XMLDocument instanceof Document');\n" ++
            "    assert_equals(x1.nodeType, 9);\n" ++
            "    var x2 = document.implementation.createDocument(null, 'root', null);\n" ++
            "    assert_true(x2 instanceof XMLDocument, 'createDocument instanceof XMLDocument');\n" ++
            "    assert_equals(x2.documentElement.tagName, 'root');\n" ++
            "    var x3 = document.createDocument('http://www.w3.org/1999/xhtml', 'html', null);\n" ++
            "    assert_true(x3 instanceof XMLDocument, 'document.createDocument instanceof XMLDocument');\n" ++
            "  }, 'XMLDocument and DOMImplementation compat');\n" ++
            "</script></body></html>";

        let report = runner.runHtmlTest(std.heap.page_allocator, "dom/xml_doc.html", html) catch unreachable;
        defer report.deinit(std.heap.page_allocator);

        expect_eq(report.passed, true);
        expect_eq(report.subtests_passed, @as(u32, 1));
        expect_eq(report.subtests_failed, @as(u32, 0));
    });

    test("8. WPT iframe same-origin contentWindow, contentDocument, and constructors", () => {
        const runner = WptNativeRunner.init();
        const html =
            "<!DOCTYPE html><html><body><script>\n" ++
            "  test(function() {\n" ++
            "    var frame = document.createElement('iframe');\n" ++
            "    document.body.appendChild(frame);\n" ++
            "    assert_true(frame.contentWindow !== undefined && frame.contentWindow !== null, 'contentWindow exists');\n" ++
            "    assert_true(frame.contentDocument !== undefined && frame.contentDocument !== null, 'contentDocument exists');\n" ++
            "    assert_equals(frame.contentWindow.document, frame.contentDocument);\n" ++
            "    assert_equals(frame.contentDocument.defaultView, frame.contentWindow);\n" ++
            "    var c = new frame.contentWindow.Comment('hello');\n" ++
            "    assert_equals(c.nodeType, 8);\n" ++
            "    assert_equals(c.data, 'hello');\n" ++
            "    assert_equals(c.ownerDocument, frame.contentDocument);\n" ++
            "    var t = new frame.contentWindow.Text('world');\n" ++
            "    assert_equals(t.nodeType, 3);\n" ++
            "    assert_equals(t.data, 'world');\n" ++
            "    assert_equals(t.ownerDocument, frame.contentDocument);\n" ++
            "    var df = new frame.contentWindow.DocumentFragment();\n" ++
            "    assert_equals(df.nodeType, 11);\n" ++
            "    assert_equals(df.ownerDocument, frame.contentDocument);\n" ++
            "    assert_equals(typeof frame.contentWindow.Document, 'function');\n" ++
            "    assert_equals(typeof frame.contentWindow.Element, 'function');\n" ++
            "    var el = frame.contentDocument.createElement('div');\n" ++
            "    assert_equals(el.ownerDocument, frame.contentDocument);\n" ++
            "    frame.contentDocument.body.appendChild(el);\n" ++
            "    frame.contentDocument.body.removeChild(el);\n" ++
            "  }, 'iframe contentWindow and contentDocument constructors');\n" ++
            "</script></body></html>";

        let report = runner.runHtmlTest(std.heap.page_allocator, "dom/iframe_compat.html", html) catch unreachable;
        defer report.deinit(std.heap.page_allocator);

        expect_eq(report.passed, true);
        expect_eq(report.subtests_passed, @as(u32, 1));
        expect_eq(report.subtests_failed, @as(u32, 0));
    });

    test("9. WPT HTML loads /common/ and relative support/ script tags in head and body", () => {
        const runner = WptNativeRunner.init();
        * = std.c.mkdir("temp", 0o755);
        * = std.c.mkdir("temp/wpt_scripts", 0o755);
        * = std.c.mkdir("temp/wpt_scripts/common", 0o755);
        * = std.c.mkdir("temp/wpt_scripts/dom", 0o755);
        * = std.c.mkdir("temp/wpt_scripts/dom/support", 0o755);
        defer {
            * = std.c.unlink("temp/wpt_scripts/common/utils.js");
            * = std.c.unlink("temp/wpt_scripts/dom/support/helper.js");
            * = std.c.unlink("temp/wpt_scripts/dom/test_scripts.html");
            * = std.c.rmdir("temp/wpt_scripts/dom/support");
            * = std.c.rmdir("temp/wpt_scripts/dom");
            * = std.c.rmdir("temp/wpt_scripts/common");
            * = std.c.rmdir("temp/wpt_scripts");
        }

        const utils_js = "globalThis.__commonLoaded = 'yes';\n";
        const fd1: c_int = std.c.open("temp/wpt_scripts/common/utils.js", .{ .ACCMODE = .WRONLY, .CREAT = true, .TRUNC = true }, @as(c_uint, 0o644));
        expect_eq(fd1 >= 0, true);
        * = std.c.write(fd1, utils_js.ptr, utils_js.len);
        * = std.c.close(fd1);

        const helper_js = "globalThis.__supportLoaded = 42;\n";
        const fd2: c_int = std.c.open("temp/wpt_scripts/dom/support/helper.js", .{ .ACCMODE = .WRONLY, .CREAT = true, .TRUNC = true }, @as(c_uint, 0o644));
        expect_eq(fd2 >= 0, true);
        * = std.c.write(fd2, helper_js.ptr, helper_js.len);
        * = std.c.close(fd2);

        const html =
            "<!DOCTYPE html><html><head>\n" ++
            "  <script src=\"/resources/testharness.js\"></script>\n" ++
            "  <script src=\"/common/utils.js?v=1\"></script>\n" ++
            "</head><body>\n" ++
            "  <script src=\"support/helper.js\"></script>\n" ++
            "  <script>\n" ++
            "    test(function() {\n" ++
            "      assert_equals(globalThis.__commonLoaded, 'yes');\n" ++
            "      assert_equals(globalThis.__supportLoaded, 42);\n" ++
            "    }, 'loaded common and support scripts');\n" ++
            "  </script>\n" ++
            "</body></html>\n";
        const fd3: c_int = std.c.open("temp/wpt_scripts/dom/test_scripts.html", .{ .ACCMODE = .WRONLY, .CREAT = true, .TRUNC = true }, @as(c_uint, 0o644));
        expect_eq(fd3 >= 0, true);
        * = std.c.write(fd3, html.ptr, html.len);
        * = std.c.close(fd3);

        let report = runner.runWptFile(std.heap.page_allocator, "temp/wpt_scripts", "dom/test_scripts.html") catch unreachable;
        defer report.deinit(std.heap.page_allocator);

        expect_eq(report.passed, true);
        expect_eq(report.subtests_passed, @as(u32, 1));
        expect_eq(report.subtests_failed, @as(u32, 0));
    });

    test("10. WPT initial <style> cascade layout and assert_approx_equals", () => {
        const runner = WptNativeRunner.init();
        const html =
            "<!DOCTYPE html><html><head>\n" ++
            "  <style>\n" ++
            "    body { margin: 0; }\n" ++
            "    #box { width: 120px; height: 45px; margin-left: 10px; margin-top: 20px; }\n" ++
            "  </style>\n" ++
            "</head><body>\n" ++
            "  <div id=\"box\"></div>\n" ++
            "  <script>\n" ++
            "    test(function() {\n" ++
            "      var box = document.getElementById('box');\n" ++
            "      assert_approx_equals(box.offsetWidth, 120, 0.5, 'offsetWidth');\n" ++
            "      assert_approx_equals(box.offsetHeight, 45, 0.5, 'offsetHeight');\n" ++
            "      assert_approx_equals(box.offsetLeft, 10, 0.5, 'offsetLeft');\n" ++
            "      assert_approx_equals(box.offsetTop, 20, 0.5, 'offsetTop');\n" ++
            "      assert_throws_js(Error, function() { assert_approx_equals(10, 12, 1, 'too far'); });\n" ++
            "      assert_throws_js(Error, function() { assert_approx_equals('10', 10, 1, 'non-number'); });\n" ++
            "      assert_array_approx_equals([1.0, 2.01], [1.02, 2.0], 0.05, 'array approx');\n" ++
            "      assert_throws_js(Error, function() { assert_array_approx_equals([1.0], [1.0, 2.0], 0.1, 'len mismatch'); });\n" ++
            "      assert_throws_js(Error, function() { assert_array_approx_equals([1.0, 2.5], [1.0, 2.0], 0.1, 'elem diff'); });\n" ++
            "      var ifr = document.createElement('iframe');\n" ++
            "      ifr.setAttribute('src', 'javascript:\"hi\"');\n" ++
            "      document.body.appendChild(ifr);\n" ++
            "      assert_equals(ifr.contentDocument.contentType, 'text/html', 'javascript uri contentType');\n" ++
            "    }, 'initial style cascade layout and assert_approx_equals');\n" ++
            "  </script>\n" ++
            "</body></html>\n";

        let report = runner.runHtmlTest(std.heap.page_allocator, "css/initial_style_layout.html", html) catch unreachable;
        defer report.deinit(std.heap.page_allocator);

        expect_eq(report.passed, true);
        expect_eq(report.subtests_passed, @as(u32, 1));
        expect_eq(report.subtests_failed, @as(u32, 0));

        const xhtml =
            "<html xmlns=\"http://www.w3.org/1999/xhtml\"><head><title>compat</title></head><body><script>\n" ++
            "  test(function() {\n" ++
            "    assert_equals(document.compatMode, 'CSS1Compat');\n" ++
            "    assert_equals(document.contentType, 'application/xhtml+xml');\n" ++
            "    assert_equals(document._contentType, 'application/xhtml+xml');\n" ++
            "  }, 'xhtml compatMode');\n" ++
            "  generate_tests(function(a, b) {\n" ++
            "    assert_equals(a + 1, b);\n" ++
            "  }, [['gen1', 1, 2], ['gen2', 10, 11]]);\n" ++
            "</script></body></html>\n";
        let xhtml_report = runner.runHtmlTest(std.heap.page_allocator, "dom/document-compatmode-06.xhtml", xhtml) catch unreachable;
        defer xhtml_report.deinit(std.heap.page_allocator);

        expect_eq(xhtml_report.passed, true);
        expect_eq(xhtml_report.subtests_passed, @as(u32, 3));
        expect_eq(xhtml_report.subtests_failed, @as(u32, 0));
    });

    test("11. WPT setup(func, properties) executes callback and handles explicit_done and errors", () => {
        const runner = WptNativeRunner.init();

        const html_fn =
            "<!DOCTYPE html><html><body><script>\n" ++
            "  var val = 0;\n" ++
            "  setup(function() { val = 42; });\n" ++
            "  test(function() { assert_equals(val, 42); }, 'setup callback ran');\n" ++
            "</script></body></html>\n";
        let rep_fn = runner.runHtmlTest(std.heap.page_allocator, "dom/setup_fn.html", html_fn) catch unreachable;
        defer rep_fn.deinit(std.heap.page_allocator);
        expect_eq(rep_fn.passed, true);
        expect_eq(rep_fn.subtests_passed, @as(u32, 1));

        const html_explicit_missing =
            "<!DOCTYPE html><html><body><script>\n" ++
            "  setup({ explicit_done: true });\n" ++
            "  test(function() { assert_true(true); }, 'missing done');\n" ++
            "</script></body></html>\n";
        let rep_missing = runner.runHtmlTest(std.heap.page_allocator, "dom/setup_explicit_missing.html", html_explicit_missing) catch unreachable;
        defer rep_missing.deinit(std.heap.page_allocator);
        expect_eq(rep_missing.passed, false);

        const html_explicit_done =
            "<!DOCTYPE html><html><body><script>\n" ++
            "  var ready = false;\n" ++
            "  setup(function() { ready = true; }, { explicit_done: true });\n" ++
            "  test(function() { assert_true(ready); }, 'with done');\n" ++
            "  done();\n" ++
            "</script></body></html>\n";
        let rep_done = runner.runHtmlTest(std.heap.page_allocator, "dom/setup_explicit_done.html", html_explicit_done) catch unreachable;
        defer rep_done.deinit(std.heap.page_allocator);
        expect_eq(rep_done.passed, true);
        expect_eq(rep_done.subtests_passed, @as(u32, 1));

        const html_err =
            "<!DOCTYPE html><html><body><script>\n" ++
            "  setup(function() { throw new Error('setup boom'); });\n" ++
            "  test(function() { assert_true(true); }, 'after error');\n" ++
            "</script></body></html>\n";
        let rep_err = runner.runHtmlTest(std.heap.page_allocator, "dom/setup_err.html", html_err) catch unreachable;
        defer rep_err.deinit(std.heap.page_allocator);
        expect_eq(rep_err.passed, false);
    });

    test("12. sync test() t.step_func/step_func_done/unreached_func and promise_rejects_exactly", () => {
        const runner = WptNativeRunner.init();

        const html =
            "<!DOCTYPE html><html><body><script>\n" ++
            "  test(function(t) {\n" ++
            "    var calls = 0;\n" ++
            "    var obj = { val: 7 };\n" ++
            "    t.step(function(x) { calls += x + this.val; }, obj, 3);\n" ++
            "    assert_equals(calls, 10);\n" ++
            "    var fn1 = t.step_func(function(a, b) { calls += a * b; });\n" ++
            "    fn1(2, 4);\n" ++
            "    assert_equals(calls, 18);\n" ++
            "    var fn2 = t.step_func_done(function(a) { calls += a; });\n" ++
            "    fn2(5);\n" ++
            "    assert_equals(calls, 23);\n" ++
            "    var unreach = t.unreached_func('should not run');\n" ++
            "    assert_equals(typeof unreach, 'function');\n" ++
            "  }, 'sync test step helpers');\n" ++
            "  test(function(t) {\n" ++
            "    var unreach = t.unreached_func('boom');\n" ++
            "    unreach();\n" ++
            "  }, 'sync test unreached_func fails');\n" ++
            "  promise_test(function(t) {\n" ++
            "    var sentinel = { tag: 'exact' };\n" ++
            "    return promise_rejects_exactly(t, sentinel, Promise.reject(sentinel), 'exact match');\n" ++
            "  }, 'promise_rejects_exactly passes on exact match');\n" ++
            "  promise_test(function(t) {\n" ++
            "    var s1 = { tag: 'a' };\n" ++
            "    var s2 = { tag: 'b' };\n" ++
            "    return promise_rejects_exactly(t, s1, Promise.reject(s2), 'mismatch');\n" ++
            "  }, 'promise_rejects_exactly fails on mismatch');\n" ++
            "  promise_test(function(t) {\n" ++
            "    return promise_rejects_exactly(t, 'err', Promise.resolve('ok'), 'resolved');\n" ++
            "  }, 'promise_rejects_exactly fails on resolve');\n" ++
            "  promise_test(function(t) {\n" ++
            "    return promise_rejects_js(t, TypeError, Promise.reject(new TypeError('bad')), 'type error');\n" ++
            "  }, 'promise_rejects_js passes');\n" ++
            "  promise_test(function(t) {\n" ++
            "    return promise_rejects_dom(t, 'NotFoundError', Promise.reject(new DOMException('missing', 'NotFoundError')), 'dom error');\n" ++
            "  }, 'promise_rejects_dom passes');\n" ++
            "</script></body></html>\n";

        let report = runner.runHtmlTest(std.heap.page_allocator, "dom/sync_step_and_promise_rejects.html", html) catch unreachable;
        defer report.deinit(std.heap.page_allocator);

        expect_eq(report.passed, false);
        expect_eq(report.subtests_passed, @as(u32, 4));
        expect_eq(report.subtests_failed, @as(u32, 3));
    });

    test("13. WPT promise_setup(func, properties) serializes before promise_test and handles errors", () => {
        const runner = WptNativeRunner.init();

        const html_ok =
            "<!DOCTYPE html><html><body><script>\n" ++
            "  var order = [];\n" ++
            "  var ready = false;\n" ++
            "  promise_setup(function() {\n" ++
            "    order.push('setup_start');\n" ++
            "    return Promise.resolve().then(function() {\n" ++
            "      ready = true;\n" ++
            "      order.push('setup_done');\n" ++
            "    });\n" ++
            "  }, { explicit_done: true });\n" ++
            "  promise_test(function() {\n" ++
            "    assert_true(ready, 'setup should finish before promise_test');\n" ++
            "    order.push('test1');\n" ++
            "    return Promise.resolve().then(function() {\n" ++
            "      order.push('test1_done');\n" ++
            "    });\n" ++
            "  }, 'first promise_test sees setup state');\n" ++
            "  promise_test(function() {\n" ++
            "    order.push('test2');\n" ++
            "    assert_array_equals(order, ['setup_start', 'setup_done', 'test1', 'test1_done', 'test2']);\n" ++
            "    done();\n" ++
            "    return Promise.resolve();\n" ++
            "  }, 'second promise_test runs serially after first');\n" ++
            "</script></body></html>\n";
        let rep_ok = runner.runHtmlTest(std.heap.page_allocator, "dom/promise_setup_ok.html", html_ok) catch unreachable;
        defer rep_ok.deinit(std.heap.page_allocator);
        expect_eq(rep_ok.passed, true);
        expect_eq(rep_ok.subtests_passed, @as(u32, 2));
        expect_eq(rep_ok.subtests_failed, @as(u32, 0));

        const html_explicit_missing =
            "<!DOCTYPE html><html><body><script>\n" ++
            "  promise_setup(function() { return Promise.resolve(); }, { explicit_done: true });\n" ++
            "  promise_test(function() { return Promise.resolve(); }, 'missing done');\n" ++
            "</script></body></html>\n";
        let rep_missing = runner.runHtmlTest(std.heap.page_allocator, "dom/promise_setup_missing_done.html", html_explicit_missing) catch unreachable;
        defer rep_missing.deinit(std.heap.page_allocator);
        expect_eq(rep_missing.passed, false);

        const html_err =
            "<!DOCTYPE html><html><body><script>\n" ++
            "  promise_setup(function() { return Promise.reject(new Error('promise_setup boom')); });\n" ++
            "  promise_test(function() { assert_true(true); return Promise.resolve(); }, 'after error');\n" ++
            "</script></body></html>\n";
        let rep_err = runner.runHtmlTest(std.heap.page_allocator, "dom/promise_setup_err.html", html_err) catch unreachable;
        defer rep_err.deinit(std.heap.page_allocator);
        expect_eq(rep_err.passed, false);
    });

    test("14. WPT assert_throws_exactly checks SameValue equality on thrown exception", () => {
        const runner = WptNativeRunner.init();

        const html =
            "<!DOCTYPE html><html><body><script>\n" ++
            "  test(function() {\n" ++
            "    var sentinel = { tag: 'exact' };\n" ++
            "    assert_throws_exactly(sentinel, function() { throw sentinel; }, 'exact object');\n" ++
            "    assert_throws_exactly(NaN, function() { throw NaN; }, 'exact NaN');\n" ++
            "    assert_throws_exactly(-0, function() { throw -0; }, 'exact -0');\n" ++
            "  }, 'assert_throws_exactly passes on SameValue match');\n" ++
            "  test(function() {\n" ++
            "    assert_throws_exactly({ tag: 'a' }, function() { throw { tag: 'a' }; }, 'distinct object');\n" ++
            "  }, 'assert_throws_exactly fails on distinct object');\n" ++
            "  test(function() {\n" ++
            "    assert_throws_exactly(+0, function() { throw -0; }, 'signed zero mismatch');\n" ++
            "  }, 'assert_throws_exactly fails on +0 vs -0');\n" ++
            "  test(function() {\n" ++
            "    assert_throws_exactly('err', function() {}, 'no throw');\n" ++
            "  }, 'assert_throws_exactly fails when function does not throw');\n" ++
            "</script></body></html>\n";

        let report = runner.runHtmlTest(std.heap.page_allocator, "dom/assert_throws_exactly.html", html) catch unreachable;
        defer report.deinit(std.heap.page_allocator);

        expect_eq(report.passed, false);
        expect_eq(report.subtests_passed, @as(u32, 1));
        expect_eq(report.subtests_failed, @as(u32, 3));
    });

    test("15. WPT -crash.html without testharness.js allows top-level JS exceptions", () => {
        const runner = WptNativeRunner.init();
        const crash_html =
            "<!DOCTYPE html>\n" ++
            "<meta charset=\"utf-8\">\n" ++
            "<script>throw new TypeError('expected WebIDL rejection');</script>\n";

        let report = runner.runHtmlTest(std.heap.page_allocator, "css/cssom/invalid-assignment-crash.html", crash_html) catch unreachable;
        defer report.deinit(std.heap.page_allocator);

        expect_eq(report.passed, true);
        expect_eq(report.subtests_failed, @as(u32, 0));
    });

    test("16. WPT script type=module resolves relative ES module imports", () => {
        const runner = WptNativeRunner.init();
        * = std.c.mkdir("temp", 0o755);
        * = std.c.mkdir("temp/wpt_mod", 0o755);
        * = std.c.mkdir("temp/wpt_mod/css", 0o755);
        * = std.c.mkdir("temp/wpt_mod/css/support", 0o755);
        defer {
            * = std.c.unlink("temp/wpt_mod/css/support/mod_helper.js");
            * = std.c.unlink("temp/wpt_mod/css/test_mod.html");
            * = std.c.rmdir("temp/wpt_mod/css/support");
            * = std.c.rmdir("temp/wpt_mod/css");
            * = std.c.rmdir("temp/wpt_mod");
        }

        const mod_js = "export function addTen(x) { return x + 10; }\n";
        const fd1: c_int = std.c.open("temp/wpt_mod/css/support/mod_helper.js", .{ .ACCMODE = .WRONLY, .CREAT = true, .TRUNC = true }, @as(c_uint, 0o644));
        expect_eq(fd1 >= 0, true);
        * = std.c.write(fd1, mod_js.ptr, mod_js.len);
        * = std.c.close(fd1);

        const html =
            "<!DOCTYPE html><html><head>\n" ++
            "  <script src=\"/resources/testharness.js\"></script>\n" ++
            "</head><body>\n" ++
            "  <script type=\"module\">\n" ++
            "    import { addTen } from \"./support/mod_helper.js\";\n" ++
            "    test(function() {\n" ++
            "      assert_equals(addTen(32), 42);\n" ++
            "    }, 'es module import works');\n" ++
            "  </script>\n" ++
            "</body></html>\n";
        const fd2: c_int = std.c.open("temp/wpt_mod/css/test_mod.html", .{ .ACCMODE = .WRONLY, .CREAT = true, .TRUNC = true }, @as(c_uint, 0o644));
        expect_eq(fd2 >= 0, true);
        * = std.c.write(fd2, html.ptr, html.len);
        * = std.c.close(fd2);

        let report = runner.runWptFile(std.heap.page_allocator, "temp/wpt_mod", "css/test_mod.html") catch unreachable;
        defer report.deinit(std.heap.page_allocator);

        expect_eq(report.passed, true);
        expect_eq(report.subtests_passed, @as(u32, 1));
        expect_eq(report.subtests_failed, @as(u32, 0));
    });

    test("17. WPT named iframe exposes global window property and Proxy", () => {
        const runner = WptNativeRunner.init();
        const html =
            "<!DOCTYPE html><html><body>\n" ++
            "  <iframe name=\"namedFrameGlobal\"></iframe>\n" ++
            "  <script>\n" ++
            "    test(function() {\n" ++
            "      assert_equals(typeof namedFrameGlobal, 'object');\n" ++
            "      assert_equals(typeof namedFrameGlobal.Object, 'function');\n" ++
            "      assert_equals(typeof namedFrameGlobal.TypeError, 'function');\n" ++
            "      assert_equals(typeof namedFrameGlobal.Proxy, 'function');\n" ++
            "    }, 'named iframe mounted on globalThis');\n" ++
            "  </script>\n" ++
            "</body></html>\n";

        let report = runner.runHtmlTest(std.heap.page_allocator, "dom/named_iframe_global.html", html) catch unreachable;
        defer report.deinit(std.heap.page_allocator);

        expect_eq(report.passed, true);
        expect_eq(report.subtests_passed, @as(u32, 1));
        expect_eq(report.subtests_failed, @as(u32, 0));
    });
}
