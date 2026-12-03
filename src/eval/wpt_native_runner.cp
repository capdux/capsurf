// src/eval/wpt_native_runner.cp
// CapSurf Native In-Process WPT Runner Core
// Executes WPT HTML test documents in-process using Arena DOM + LayoutTree + QuickJS-NG
// with zero subprocess / zero WebSocket overhead, reporting both file-level and subtest counts.

import { Document, NodeId, NodeType, NULL_NODE } from "../dom/dom.cp";
import { getHostMilliTimestamp } from "./host_clock.cp";
import { ComputedStyle } from "../css/cascade.cp";
import { LayoutTree } from "../layout/layout.cp";
import {
    JsRuntime,
    JsContext,
    JSValue,
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_ToInt32,
    jsIsException,
    jsIsUndefined,
    jsToBool,
} from "../js/qjs_engine.cp";
import { JsDomContext, mountDom } from "../js/dom_binding.cp";

pub const WPT_TESTHARNESS_SHIM: []const u8 =
    "(function(root) {\n" ++
    "  var report = {\n" ++
    "    complete: false,\n" ++
    "    status: { status: 'OK', message: '' },\n" ++
    "    tests: []\n" ++
    "  };\n" ++
    "  root.__capsurfWptReport = report;\n" ++
    "  if (typeof window !== 'undefined' && window !== root) {\n" ++
    "    window.__capsurfWptReport = report;\n" ++
    "  }\n" ++
    "  function _fmt(v) {\n" ++
    "    if (v === null) return 'null';\n" ++
    "    if (v === undefined) return 'undefined';\n" ++
    "    if (typeof v === 'string') return JSON.stringify(v);\n" ++
    "    try { return String(v); } catch (e) { return '[object]'; }\n" ++
    "  }\n" ++
    "  function _fail(msg) {\n" ++
    "    throw new Error(msg);\n" ++
    "  }\n" ++
    "  function assert_equals(actual, expected, description) {\n" ++
    "    var eq = (actual === expected) ? (actual !== 0 || 1 / actual === 1 / expected) : (actual !== actual && expected !== expected);\n" ++
    "    if (!eq) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_equals: expected ' + _fmt(expected) + ' but got ' + _fmt(actual));\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_not_equals(actual, expected, description) {\n" ++
    "    var eq = (actual === expected) ? (actual !== 0 || 1 / actual === 1 / expected) : (actual !== actual && expected !== expected);\n" ++
    "    if (eq) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_not_equals: got disallowed value ' + _fmt(actual));\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_true(actual, description) {\n" ++
    "    if (actual !== true) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_true: expected true got ' + _fmt(actual));\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_false(actual, description) {\n" ++
    "    if (actual !== false) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_false: expected false got ' + _fmt(actual));\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_array_equals(actual, expected, description) {\n" ++
    "    if (!actual || !expected || actual.length !== expected.length) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_array_equals: length mismatch');\n" ++
    "    }\n" ++
    "    for (var i = 0; i < expected.length; i++) {\n" ++
    "      assert_equals(actual[i], expected[i], (description ? description + ' ' : '') + 'index ' + i);\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_in_array(actual, expected, description) {\n" ++
    "    if (!expected || expected.indexOf(actual) === -1) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_in_array failed');\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_regexp_match(actual, expected, description) {\n" ++
    "    if (!expected || !expected.test(String(actual))) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_regexp_match failed');\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_implements(condition, description) {\n" ++
    "    if (!condition) _fail((description ? description + ': ' : '') + 'assert_implements failed');\n" ++
    "  }\n" ++
    "  function assert_implements_optional(condition, description) {\n" ++
    "    if (!condition) _fail((description ? description + ': ' : '') + 'assert_implements_optional failed');\n" ++
    "  }\n" ++
    "  function async_test(func, name) {\n" ++
    "    var tname = typeof func === 'string' ? func : (name || 'async_test');\n" ++
    "    var t = {\n" ++
    "      name: tname,\n" ++
    "      _done: false,\n" ++
    "      step: function(f) { try { f(); } catch (e) { report.tests.push({ name: tname, status: 'FAIL', message: String(e) }); this._done = true; } },\n" ++
    "      step_func: function(f) { var s = this; return function() { var a = arguments; s.step(function() { f.apply(null, a); }); }; },\n" ++
    "      step_func_done: function(f) { var s = this; return function() { var a = arguments; s.step(function() { if (f) f.apply(null, a); s.done(); }); }; },\n" ++
    "      done: function() { if (!this._done) { this._done = true; report.tests.push({ name: tname, status: 'PASS', message: '' }); } },\n" ++
    "      unreached_func: function(msg) { return function() { _fail(msg || 'unreached_func called'); }; }\n" ++
    "    };\n" ++
    "    if (typeof func === 'function') { try { func(t); } catch (e) { report.tests.push({ name: tname, status: 'FAIL', message: String(e) }); t._done = true; } }\n" ++
    "    return t;\n" ++
    "  }\n" ++
    "  function assert_throws_dom(type, func_or_ctor, fn_or_desc, maybe_desc) {\n" ++
    "    var fn = func_or_ctor;\n" ++
    "    var desc = fn_or_desc;\n" ++
    "    if (typeof fn_or_desc === 'function') {\n" ++
    "      fn = fn_or_desc;\n" ++
    "      desc = maybe_desc;\n" ++
    "    }\n" ++
    "    var threw = false;\n" ++
    "    var caught = null;\n" ++
    "    try { fn(); } catch (e) { threw = true; caught = e; }\n" ++
    "    if (!threw) {\n" ++
    "      _fail((desc ? desc + ': ' : '') + 'assert_throws_dom: function did not throw');\n" ++
    "    }\n" ++
    "    if (typeof type === 'string') {\n" ++
    "      var cname = caught && caught.name ? String(caught.name) : '';\n" ++
    "      var cstr = String(caught);\n" ++
    "      if (cname !== type && cstr.indexOf(type) === -1) {\n" ++
    "        _fail((desc ? desc + ': ' : '') + 'assert_throws_dom: expected ' + type + ' but got ' + (cname || cstr));\n" ++
    "      }\n" ++
    "    } else if (typeof type === 'number') {\n" ++
    "      if (!caught || caught.code !== type) {\n" ++
    "        _fail((desc ? desc + ': ' : '') + 'assert_throws_dom: expected code ' + type + ' but got ' + (caught ? caught.code : 'none'));\n" ++
    "      }\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_throws_js(ctor, fn, description) {\n" ++
    "    var threw = false;\n" ++
    "    var caught = null;\n" ++
    "    try { fn(); } catch (e) { threw = true; caught = e; }\n" ++
    "    if (!threw) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_throws_js: function did not throw');\n" ++
    "    }\n" ++
    "    if (typeof ctor === 'function') {\n" ++
    "      var ok = (caught instanceof ctor) || (caught && caught.name === ctor.name);\n" ++
    "      if (!ok) {\n" ++
    "        _fail((description ? description + ': ' : '') + 'assert_throws_js: expected ' + ctor.name + ' but got ' + (caught && caught.name ? caught.name : String(caught)));\n" ++
    "      }\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function test(fn, name) {\n" ++
    "    var cleanups = [];\n" ++
    "    var t = {\n" ++
    "      name: name || '',\n" ++
    "      step: function(f) { return f.call(t); },\n" ++
    "      add_cleanup: function(f) { if (typeof f === 'function') cleanups.push(f); },\n" ++
    "      done: function() {}\n" ++
    "    };\n" ++
    "    var status = 'PASS';\n" ++
    "    var message = '';\n" ++
    "    try {\n" ++
    "      fn.call(t, t);\n" ++
    "    } catch (e) {\n" ++
    "      status = 'FAIL';\n" ++
    "      message = (e && e.message) ? String(e.message) : String(e);\n" ++
    "    } finally {\n" ++
    "      for (var i = 0; i < cleanups.length; i++) {\n" ++
    "        try { cleanups[i](); } catch (_ce) {}\n" ++
    "      }\n" ++
    "    }\n" ++
    "    report.tests.push({ name: String(name || ''), status: status, message: message });\n" ++
    "  }\n" ++
    "  function promise_test(fn, name) {\n" ++
    "    var entry = { name: String(name || ''), status: 'FAIL', message: 'promise did not settle' };\n" ++
    "    report.tests.push(entry);\n" ++
    "    var t = { name: name || '', add_cleanup: function() {}, done: function() {} };\n" ++
    "    try {\n" ++
    "      Promise.resolve(fn.call(t, t)).then(\n" ++
    "        function() { entry.status = 'PASS'; entry.message = ''; },\n" ++
    "        function(e) { entry.status = 'FAIL'; entry.message = (e && e.message) ? String(e.message) : String(e); }\n" ++
    "      );\n" ++
    "    } catch (e) {\n" ++
    "      entry.status = 'FAIL';\n" ++
    "      entry.message = (e && e.message) ? String(e.message) : String(e);\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function done() {\n" ++
    "    report.complete = true;\n" ++
    "  }\n" ++
    "  function setup() {}\n" ++
    "  root.test = test;\n" ++
    "  root.promise_test = promise_test;\n" ++
    "  root.assert_equals = assert_equals;\n" ++
    "  root.assert_not_equals = assert_not_equals;\n" ++
    "  root.assert_true = assert_true;\n" ++
    "  root.assert_false = assert_false;\n" ++
    "  root.assert_array_equals = assert_array_equals;\n" ++
    "  root.assert_in_array = assert_in_array;\n" ++
    "  root.assert_regexp_match = assert_regexp_match;\n" ++
    "  root.assert_implements = assert_implements;\n" ++
    "  root.assert_implements_optional = assert_implements_optional;\n" ++
    "  root.async_test = async_test;\n" ++
    "  root.assert_throws_dom = assert_throws_dom;\n" ++
    "  root.assert_throws_js = assert_throws_js;\n" ++
    "  root.done = done;\n" ++
    "  root.setup = setup;\n" ++
    "  root.__capsurfFinalizeWptReport = function() {\n" ++
    "    if (!report.complete) { report.complete = true; }\n" ++
    "  };\n" ++
    "})(typeof globalThis !== 'undefined' ? globalThis : this);\n";

pub struct WptSubtestResult {
    name: []const u8 = "";
    passed: bool = false;
    message: []const u8 = "";

    fn deinit(*_, allocator: std.mem.Allocator) {
        if (_.name.len > 0) allocator.free(_.name);
        if (_.message.len > 0) allocator.free(_.message);
        _.name = "";
        _.message = "";
    }
}

pub struct WptFileReport {
    file_path: []const u8 = "";
    passed: bool = false;
    subtests_passed: u32 = 0;
    subtests_failed: u32 = 0;
    elapsed_ms: u64 = 0;
    subtests: std.ArrayListUnmanaged(WptSubtestResult) = std.ArrayListUnmanaged(WptSubtestResult).empty;

    fn deinit(*_, allocator: std.mem.Allocator) {
        if (_.file_path.len > 0) allocator.free(_.file_path);
        _.file_path = "";
        let i: usize = 0;
        while (i < _.subtests.items.len) : (i += 1) {
            _.subtests.items[i].deinit(allocator);
        }
        _.subtests.deinit(allocator);
    }
}

pub struct WptBatchSummary {
    files_total: u32 = 0;
    files_passed: u32 = 0;
    subtests_total: u32 = 0;
    subtests_passed: u32 = 0;
    elapsed_ms: u64 = 0;
}

struct WptWorkerArg {
    wpt_root: []const u8 = "";
    rel_paths: []const []const u8 = [];
    start_idx: usize = 0;
    step: usize = 1;
    out: *WptBatchSummary;
}

fn wptWorkerMain(arg: WptWorkerArg) {
    const allocator = std.heap.page_allocator;
    const runner = WptNativeRunner{};
    let local = WptBatchSummary{};
    let i = arg.start_idx;
    while (i < arg.rel_paths.len) : (i += arg.step) {
        let rep = runner.runWptFile(allocator, arg.wpt_root, arg.rel_paths[i]) catch {
            local.files_total += 1;
            continue;
        };
        defer rep.deinit(allocator);
        local.files_total += 1;
        if (rep.passed) local.files_passed += 1;
        local.subtests_total += rep.subtests_passed + rep.subtests_failed;
        local.subtests_passed += rep.subtests_passed;
    }
    arg.out.* = local;
}

fn wptIsExecutableScriptType(script_type: []const u8): bool {
    if (script_type.len == 0) return true;
    const trimmed = std.mem.trim(u8, script_type, " \t\r\n");
    if (trimmed.len == 0) return true;
    if (std.ascii.eqlIgnoreCase(trimmed, "text/javascript")) return true;
    if (std.ascii.eqlIgnoreCase(trimmed, "application/javascript")) return true;
    if (std.ascii.eqlIgnoreCase(trimmed, "text/ecmascript")) return true;
    if (std.ascii.eqlIgnoreCase(trimmed, "application/ecmascript")) return true;
    if (std.ascii.eqlIgnoreCase(trimmed, "module")) return true;
    return false;
}

fn wptCollectScriptNodes(doc: *const Document, allocator: std.mem.Allocator, out: *std.ArrayListUnmanaged(NodeId))! {
    const total = doc.nodeCount();
    if (total <= 1) return;

    let stack = std.ArrayListUnmanaged(NodeId).empty;
    defer stack.deinit(allocator);

    // Push root node (id = 1)
    stack.append(allocator, 1)?;

    while (stack.items.len > 0) {
        const nid = stack.items[stack.items.len - 1];
        stack.items.len -= 1;

        if (nid == NULL_NODE || @as(usize, nid) >= total) continue;
        const node = &doc.nodes.items[@as(usize, nid)];

        if (node.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(node.tag_name, "script")) {
            out.append(allocator, nid)?;
            continue;
        }

        // Push children in reverse order so pre-order DFS visits in exact document order
        let child = node.last_child;
        while (child != NULL_NODE && @as(usize, child) < total) {
            stack.append(allocator, child)?;
            child = doc.nodes.items[@as(usize, child)].prev_sibling;
        }
    }
}

fn wptCollectScriptCode(doc: *const Document, node_id: NodeId, allocator: std.mem.Allocator, out: *std.ArrayListUnmanaged(u8))! {
    out.items.len = 0;
    if (node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len) return;
    const n = &doc.nodes.items[@as(usize, node_id)];
    if (n.text_content.len > 0) {
        out.appendSlice(allocator, n.text_content)?;
        return;
    }
    let child = n.first_child;
    while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
        const cn = &doc.nodes.items[@as(usize, child)];
        if (cn.node_type == NodeType.Text && cn.text_content.len > 0) {
            out.appendSlice(allocator, cn.text_content)?;
        }
        child = cn.next_sibling;
    }
}

fn wptReadFileAlloc(allocator: std.mem.Allocator, full_path: []const u8): ([]u8)! {
    if (full_path.len == 0 || full_path.len >= 4095) return error.PathTooLong;
    let path_buf: [4096]u8 = [0; 4096];
    std.mem.copyForwards(u8, path_buf[0..full_path.len], full_path);
    path_buf[full_path.len] = 0;
    const path_ptr = unsafe { @as([*:0]const u8, @ptrCast(&path_buf)) };
    const fd = std.c.open(path_ptr, .{});
    if (fd < 0) return error.FileOpenFailed;
    defer * = std.c.close(fd);

    let out = std.ArrayListUnmanaged(u8).empty;
    errdefer out.deinit(allocator);
    let chunk: [8192]u8 = [0; 8192];
    while (true) {
        const n = std.c.read(fd, &chunk, chunk.len);
        if (n <= 0) break;
        const un: usize = @intCast(n);
        out.appendSlice(allocator, chunk[0..un])?;
        if (out.items.len > 16 * 1024 * 1024) break;
    }
    return out.toOwnedSlice(allocator);
}

fn wptJoinPath(allocator: std.mem.Allocator, base: []const u8, rel: []const u8): ([]u8)! {
    let out = std.ArrayListUnmanaged(u8).empty;
    errdefer out.deinit(allocator);
    out.appendSlice(allocator, base)?;
    const base_slash = base.len > 0 && base[base.len - 1] == '/';
    const rel_slash = rel.len > 0 && rel[0] == '/';
    if (!base_slash && !rel_slash) {
        out.append(allocator, '/')?;
    } else if (base_slash && rel_slash) {
        out.appendSlice(allocator, rel[1..])?;
        return out.toOwnedSlice(allocator);
    }
    out.appendSlice(allocator, rel)?;
    return out.toOwnedSlice(allocator);
}

fn wptDirname(path: []const u8): []const u8 {
    if (idx := std.mem.lastIndexOfScalar(u8, path, '/')) {
        return path[0..idx];
    }
    return "";
}

fn wptIsBuiltinHarnessSrc(src: []const u8): bool {
    return std.mem.endsWith(u8, src, "/resources/testharness.js") ||
        std.mem.endsWith(u8, src, "/resources/testharnessreport.js") ||
        std.mem.eql(u8, src, "testharness.js") ||
        std.mem.eql(u8, src, "testharnessreport.js");
}

fn wptResolveScriptPath(allocator: std.mem.Allocator, wpt_root: []const u8, rel_test: []const u8, src_attr: []const u8): ([]u8)! {
    if (src_attr.len > 0 && src_attr[0] == '/') {
        return wptJoinPath(allocator, wpt_root, src_attr);
    }
    const base_dir = wptJoinPath(allocator, wpt_root, wptDirname(rel_test))?;
    defer allocator.free(base_dir);
    return wptJoinPath(allocator, base_dir, src_attr);
}

fn wptDupeString(allocator: std.mem.Allocator, s: []const u8): ([]const u8)! {
    if (s.len == 0) return "";
    return allocator.dupe(u8, s);
}

fn wptReadJsPropString(ctx: *const JsContext, obj: JSValue, prop: [*c]const u8, allocator: std.mem.Allocator): ([]const u8)! {
    const val = JS_GetPropertyStr(ctx.raw_ctx, obj, prop);
    defer ctx.freeValue(val);
    if (jsIsUndefined(val) || jsIsException(val)) return "";
    const raw = ctx.toCString(val);
    defer std.heap.page_allocator.free(raw);
    return wptDupeString(allocator, raw);
}

pub struct WptNativeRunner {
    mem_limit_bytes: usize = 32 * 1024 * 1024;
    reduction_limit: u32 = 500000;
    viewport_width: f32 = 800.0;
    viewport_height: f32 = 600.0;

    static fn init(): WptNativeRunner {
        return WptNativeRunner{};
    }

    fn runHtmlTest(allocator: std.mem.Allocator, name: []const u8, html: []const u8): WptFileReport! {
        return _.runHtmlTestWithRoot(allocator, "", name, html);
    }

    fn runWptFile(allocator: std.mem.Allocator, wpt_root: []const u8, rel_path: []const u8): WptFileReport! {
        const full_path = wptJoinPath(allocator, wpt_root, rel_path)?;
        defer allocator.free(full_path);
        const html = wptReadFileAlloc(allocator, full_path)?;
        defer allocator.free(html);
        return _.runHtmlTestWithRoot(allocator, wpt_root, rel_path, html);
    }

    fn runWptFileBatch(allocator: std.mem.Allocator, wpt_root: []const u8, rel_paths: []const []const u8): WptBatchSummary! {
        const start_ms = getHostMilliTimestamp();
        let summary = WptBatchSummary{};
        let i: usize = 0;
        while (i < rel_paths.len) : (i += 1) {
            let rep = _.runWptFile(allocator, wpt_root, rel_paths[i]) catch {
                summary.files_total += 1;
                continue;
            };
            defer rep.deinit(allocator);
            summary.files_total += 1;
            if (rep.passed) summary.files_passed += 1;
            summary.subtests_total += rep.subtests_passed + rep.subtests_failed;
            summary.subtests_passed += rep.subtests_passed;
        }
        const end_ms = getHostMilliTimestamp();
        if (end_ms > start_ms) {
            summary.elapsed_ms = @as(u64, @intCast(end_ms - start_ms));
        }
        return summary;
    }

    /// Multi-threaded in-process WPT batch runner (zero subprocess, zero WebSocket).
    fn runWptFileBatchConcurrent(
        allocator: std.mem.Allocator,
        wpt_root: []const u8,
        rel_paths: []const []const u8,
        requested_workers: usize,
    ): WptBatchSummary! {
        if (rel_paths.len <= 1 || requested_workers <= 1) {
            return _.runWptFileBatch(allocator, wpt_root, rel_paths);
        }
        const workers = @min(@min(requested_workers, rel_paths.len), @as(usize, 16));
        const start_ms = getHostMilliTimestamp();

        let partials: [16]WptBatchSummary = [WptBatchSummary{}; 16];
        let handles: [16](std.Thread)? = [null; 16];

        let wi: usize = 0;
        while (wi < workers) : (wi += 1) {
            const arg = WptWorkerArg{
                wpt_root: wpt_root,
                rel_paths: rel_paths,
                start_idx: wi,
                step: workers,
                out: &partials[wi],
            };
            handles[wi] = std.Thread.spawn(.{}, wptWorkerMain, .{arg}) catch null;
            if (handles[wi] == null) {
                wptWorkerMain(arg);
            }
        }

        let ji: usize = 0;
        while (ji < workers) : (ji += 1) {
            if (h := handles[ji]) {
                h.join();
            }
        }

        let summary = WptBatchSummary{};
        let ai: usize = 0;
        while (ai < workers) : (ai += 1) {
            summary.files_total += partials[ai].files_total;
            summary.files_passed += partials[ai].files_passed;
            summary.subtests_total += partials[ai].subtests_total;
            summary.subtests_passed += partials[ai].subtests_passed;
        }
        const end_ms = getHostMilliTimestamp();
        if (end_ms > start_ms) {
            summary.elapsed_ms = @as(u64, @intCast(end_ms - start_ms));
        }
        return summary;
    }

    fn runHtmlTestWithRoot(allocator: std.mem.Allocator, wpt_root: []const u8, name: []const u8, html: []const u8): WptFileReport! {
        const start_ms = getHostMilliTimestamp();

        let report = WptFileReport{
            file_path: wptDupeString(allocator, name)?,
            passed: false,
            subtests_passed: 0,
            subtests_failed: 0,
            elapsed_ms: 0,
        };
        errdefer report.deinit(allocator);

        let doc = Document.init(allocator)?;
        defer doc.deinit();

        doc.parseHtml(html)?;

        let layout = LayoutTree.init(allocator, _.viewport_width, _.viewport_height)?;
        defer layout.deinit();

        const node_count = doc.nodeCount();
        if (node_count > 0) {
            let styles = allocator.alloc(ComputedStyle, node_count)?;
            defer allocator.free(styles);
            let si: usize = 0;
            while (si < node_count) : (si += 1) {
                styles[si] = ComputedStyle{};
            }
            layout.computeLayout(&doc, styles) catch {};
        }

        // Destroy dom_ctx after ctx & rt teardown (LIFO defer order)
        let dom_ctx: (*JsDomContext)? = null;
        defer {
            if (dc := dom_ctx) {
                dc.deinitDomMutations();
                std.heap.c_allocator.destroy(dc);
            }
        }

        let rt = JsRuntime.init(_.mem_limit_bytes, _.reduction_limit)?;
        defer rt.deinit();

        let ctx = rt.createContext()?;
        defer ctx.deinit();

        dom_ctx = mountDom(&ctx, &doc, &layout)?;

        // 1. Inject built-in testharness.js shim
        const shim_val = ctx.evalWithFilename(WPT_TESTHARNESS_SHIM, "testharness.js");
        let harness_ok = true;
        if (jsIsException(shim_val)) {
            const exc = ctx.getException();
            ctx.freeValue(exc);
            harness_ok = false;
        } else {
            ctx.freeValue(shim_val);
        }

        // 2. Execute inline <script> tags in document order
        let script_nodes = std.ArrayListUnmanaged(NodeId).empty;
        defer script_nodes.deinit(allocator);
        wptCollectScriptNodes(&doc, allocator, &script_nodes)?;

        let script_buf = std.ArrayListUnmanaged(u8).empty;
        defer script_buf.deinit(allocator);

        let idx: usize = 0;
        while (idx < script_nodes.items.len) : (idx += 1) {
            const sid = script_nodes.items[idx];
            if (type_attr := doc.getAttribute(sid, "type")) {
                if (!wptIsExecutableScriptType(type_attr)) continue;
            }
            let ext_code: ([]u8)? = null;
            defer {
                if (ec := ext_code) {
                    allocator.free(ec);
                }
            }
            let code_to_eval: []const u8 = "";
            if (src_attr := doc.getAttribute(sid, "src")) {
                if (src_attr.len > 0) {
                    if (wptIsBuiltinHarnessSrc(src_attr) || wpt_root.len == 0) continue;
                    const resolved = wptResolveScriptPath(allocator, wpt_root, name, src_attr)?;
                    defer allocator.free(resolved);
                    const loaded = wptReadFileAlloc(allocator, resolved) catch continue;
                    ext_code = loaded;
                    code_to_eval = loaded;
                }
            }
            if (code_to_eval.len == 0) {
                wptCollectScriptCode(&doc, sid, allocator, &script_buf)?;
                code_to_eval = script_buf.items;
            }
            const trimmed = std.mem.trim(u8, code_to_eval, " \t\r\n");
            if (trimmed.len == 0) continue;

            const eval_val = ctx.evalWithFilename(trimmed, "<wpt-script>");
            if (jsIsException(eval_val)) {
                const exc = ctx.getException();
                defer ctx.freeValue(exc);
                const exc_str = ctx.toCString(exc);
                defer std.heap.page_allocator.free(exc_str);
                harness_ok = false;
                report.subtests_failed += 1;
                report.subtests.append(allocator, WptSubtestResult{
                    name: wptDupeString(allocator, "<harness>")?,
                    passed: false,
                    message: wptDupeString(allocator, exc_str)?,
                })?;
            } else {
                ctx.freeValue(eval_val);
            }
            ctx.drainJobs();
        }

        // 3. Finalize report and drain remaining microtasks
        const fin_val = ctx.eval("if (typeof __capsurfFinalizeWptReport === 'function') __capsurfFinalizeWptReport();");
        if (jsIsException(fin_val)) {
            const exc = ctx.getException();
            ctx.freeValue(exc);
            harness_ok = false;
        } else {
            ctx.freeValue(fin_val);
        }
        ctx.drainJobs();

        // 4. Collect window.__capsurfWptReport from QuickJS
        const global_obj = ctx.getGlobal();
        defer ctx.freeValue(global_obj);

        const report_obj = JS_GetPropertyStr(ctx.raw_ctx, global_obj, "__capsurfWptReport");
        defer ctx.freeValue(report_obj);

        let is_complete = false;
        let status_ok = false;

        if (!jsIsUndefined(report_obj) && !jsIsException(report_obj)) {
            const complete_val = JS_GetPropertyStr(ctx.raw_ctx, report_obj, "complete");
            is_complete = jsToBool(ctx.raw_ctx, complete_val);
            ctx.freeValue(complete_val);

            const status_obj = JS_GetPropertyStr(ctx.raw_ctx, report_obj, "status");
            defer ctx.freeValue(status_obj);
            if (!jsIsUndefined(status_obj) && !jsIsException(status_obj)) {
                const status_str = wptReadJsPropString(&ctx, status_obj, "status", allocator)?;
                defer if (status_str.len > 0) allocator.free(status_str);
                status_ok = std.mem.eql(u8, status_str, "OK");
            }

            const tests_val = JS_GetPropertyStr(ctx.raw_ctx, report_obj, "tests");
            defer ctx.freeValue(tests_val);

            if (!jsIsUndefined(tests_val) && !jsIsException(tests_val)) {
                const len_val = JS_GetPropertyStr(ctx.raw_ctx, tests_val, "length");
                defer ctx.freeValue(len_val);
                let raw_len: i32 = 0;
                if (JS_ToInt32(ctx.raw_ctx, &raw_len, len_val) == 0 && raw_len > 0) {
                    const count = @as(u32, @intCast(raw_len));
                    let ti: u32 = 0;
                    while (ti < count) : (ti += 1) {
                        const entry = JS_GetPropertyUint32(ctx.raw_ctx, tests_val, ti);
                        defer ctx.freeValue(entry);

                        const t_name = wptReadJsPropString(&ctx, entry, "name", allocator)?;
                        const t_status = wptReadJsPropString(&ctx, entry, "status", allocator)?;
                        defer if (t_status.len > 0) allocator.free(t_status);
                        const t_msg = wptReadJsPropString(&ctx, entry, "message", allocator)?;

                        const sub_passed = std.mem.eql(u8, t_status, "PASS");
                        if (sub_passed) {
                            report.subtests_passed += 1;
                        } else {
                            report.subtests_failed += 1;
                        }
                        report.subtests.append(allocator, WptSubtestResult{
                            name: t_name,
                            passed: sub_passed,
                            message: t_msg,
                        })?;
                    }
                }
            }
        }

        report.passed = harness_ok && status_ok && is_complete && report.subtests_failed == 0;

        const end_ms = getHostMilliTimestamp();
        if (end_ms > start_ms) {
            report.elapsed_ms = @as(u64, @intCast(end_ms - start_ms));
        }
        return report;
    }

    fn runBatch(allocator: std.mem.Allocator, names: []const []const u8, htmls: []const []const u8): WptBatchSummary! {
        const start_ms = getHostMilliTimestamp();
        let summary = WptBatchSummary{};
        const count = @min(names.len, htmls.len);

        let i: usize = 0;
        while (i < count) : (i += 1) {
            let rep = _.runHtmlTest(allocator, names[i], htmls[i])?;
            defer rep.deinit(allocator);

            summary.files_total += 1;
            if (rep.passed) {
                summary.files_passed += 1;
            }
            summary.subtests_total += rep.subtests_passed + rep.subtests_failed;
            summary.subtests_passed += rep.subtests_passed;
        }

        const end_ms = getHostMilliTimestamp();
        if (end_ms > start_ms) {
            summary.elapsed_ms = @as(u64, @intCast(end_ms - start_ms));
        }
        return summary;
    }
}
