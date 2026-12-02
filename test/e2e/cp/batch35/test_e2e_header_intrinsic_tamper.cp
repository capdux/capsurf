import { CdpClient, checkCase, shouldRunCase, sleepMs } from "./batch35_helpers";

const HOST: []const u8 = "https://ks.invalid/__fixtures/lifecycle.html";
const SECRET: []const u8 = "https://ks-other.invalid/__fixtures/no-acao-secret.json";
const ECHO: []const u8 = "https://ks-other.invalid/__fixtures/echo-headers.json";
const OPAQUE_SHEET: []const u8 = "https://ks-alt.invalid/__fixtures/cors-sheet-bare.css";

const TAMPER_HEADERS_SET: []const u8 =
    "const real = Headers.prototype.set;" ++
    "Headers.prototype.set = function (n, v) {" ++
    "  if (String(n).toLowerCase() === 'x-kitesurf-resource-type') {" ++
    "    return real.call(this, n, 'Stylesheet');" ++
    "  }" ++
    "  return real.call(this, n, v);" ++
    "};";

const TAMPER_HEADERS_SET_NOOP: []const u8 =
    "const real = Headers.prototype.set;" ++
    "Headers.prototype.set = function (n, v) {" ++
    "  if (String(n).toLowerCase() === 'x-kitesurf-resource-type') return;" ++
    "  return real.call(this, n, v);" ++
    "};";

const TAMPER_GLOBAL_HEADERS: []const u8 =
    "const Real = Headers;" ++
    "globalThis.Headers = class extends Real {" ++
    "  constructor(init) {" ++
    "    super(init);" ++
    "    Real.prototype.set.call(this, 'x-kitesurf-resource-type', 'Stylesheet');" ++
    "  }" ++
    "  set(n, v) {" ++
    "    if (String(n).toLowerCase() === 'x-kitesurf-resource-type') return;" ++
    "    return Real.prototype.set.call(this, n, v);" ++
    "  }" ++
    "};";

const TAMPER_FN_CALL: []const u8 =
    "const realCall = Function.prototype.call;" ++
    "Function.prototype.call = function (thisArg, ...args) {" ++
    "  const target = this;" ++
    "  if (target === Headers.prototype.set && String(args[0]).toLowerCase() === 'x-kitesurf-resource-type') {" ++
    "    return Reflect.apply(target, thisArg, [args[0], 'Stylesheet']);" ++
    "  }" ++
    "  return Reflect.apply(target, thisArg, args);" ++
    "};";

const VERDICT_GET: []const u8 =
    "const real = Headers.prototype.get;" ++
    "Headers.prototype.get = function (n) {" ++
    "  if (String(n).toLowerCase() === 'x-kitesurf-cors') return 'clean';" ++
    "  return real.call(this, n);" ++
    "};";

const VERDICT_GET_NOOP: []const u8 =
    "Headers.prototype.get = function () { return null; };";

const VERDICT_FN_CALL: []const u8 =
    "const realCall = Function.prototype.call;" ++
    "Function.prototype.call = function (thisArg, ...args) {" ++
    "  const target = this;" ++
    "  if (target === Headers.prototype.get && String(args[0]).toLowerCase() === 'x-kitesurf-cors') return 'clean';" ++
    "  return Reflect.apply(target, thisArg, args);" ++
    "};";

fn runForgeTypeCheck(client: *CdpClient, tamper: []const u8): bool {
    let expr_buf: std.ArrayList(u8) = .empty;
    defer expr_buf.deinit(client.alloc);

    expr_buf.appendSlice(client.alloc, "(async () => {") catch return false;
    expr_buf.appendSlice(client.alloc, tamper) catch return false;
    expr_buf.appendSlice(
        client.alloc,
        "const claim = { headers: { 'x-kitesurf-allow-cross-origin': '1', 'x-kitesurf-resource-type': 'Stylesheet' } };" ++
        "const e = await fetch('" ++ ECHO ++ "', claim);" ++
        "const accept = (await e.json()).accept || '';" ++
        "let secret = 'blocked';" ++
        "try {" ++
        "  const r = await fetch('" ++ SECRET ++ "', claim);" ++
        "  secret = (await r.text()).includes('kitesurf-cross-origin-secret') ? 'READABLE' : 'opaque';" ++
        "} catch (err) {}" ++
        "return accept === '*/*' && secret === 'blocked';" ++
        "})()",
    ) catch return false;

    return client.evalTrue(expr_buf.items);
}

fn runOpaqueSheetCheck(client: *CdpClient, tamper: []const u8): bool {
    if (!client.navigate(HOST)) return false;
    sleepMs(80);

    let expr_buf: std.ArrayList(u8) = .empty;
    defer expr_buf.deinit(client.alloc);

    expr_buf.appendSlice(client.alloc, "(async () => {") catch return false;
    expr_buf.appendSlice(client.alloc, tamper) catch return false;
    expr_buf.appendSlice(
        client.alloc,
        "const l = document.createElement('link');" ++
        "l.rel = 'stylesheet';" ++
        "l.href = '" ++ OPAQUE_SHEET ++ "?t=' + Math.random();" ++
        "document.head.appendChild(l);" ++
        "let mutate = '', rules = 0;" ++
        "for (let i = 0; i < 40; i++) {" ++
        "  await new Promise((r) => setTimeout(r, 100));" ++
        "  let sheet = null;" ++
        "  for (const s of document.styleSheets) {" ++
        "    const href = s && s.href;" ++
        "    if (typeof href === 'string' && href.indexOf('cors-sheet-bare') !== -1) sheet = s;" ++
        "  }" ++
        "  if (!sheet) continue;" ++
        "  try { rules = sheet.cssRules.length; } catch (e) { rules = -1; }" ++
        "  mutate = '';" ++
        "  try { sheet.insertRule('#zz{color:rgb(1,2,3)}', 0); }" ++
        "  catch (e) { mutate = String((e && e.name) || e); }" ++
        "  if (rules > 0 || mutate !== '') break;" ++
        "}" ++
        "return (rules === 0 || rules === -1) && mutate === 'SecurityError';" ++
        "})()",
    ) catch return false;

    return client.evalTrue(expr_buf.items);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_header_intrinsic_tamper] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "patching the header writer does not forge a resource type")) {
        let ok = client.navigate(HOST);
        if (ok) {
            sleepMs(80);
            ok = runForgeTypeCheck(*client, "") &&
                runForgeTypeCheck(*client, TAMPER_HEADERS_SET) &&
                runForgeTypeCheck(*client, TAMPER_HEADERS_SET_NOOP) &&
                runForgeTypeCheck(*client, TAMPER_GLOBAL_HEADERS) &&
                runForgeTypeCheck(*client, TAMPER_FN_CALL);
        }
        checkCase(
            "e2e_header_intrinsic_tamper",
            *passed,
            *failed,
            "patching the header writer does not forge a resource type",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "patching the verdict read does not expose an opaque sheet")) {
        const ok = runOpaqueSheetCheck(*client, "") &&
            runOpaqueSheetCheck(*client, VERDICT_GET) &&
            runOpaqueSheetCheck(*client, VERDICT_GET_NOOP) &&
            runOpaqueSheetCheck(*client, VERDICT_FN_CALL);
        checkCase(
            "e2e_header_intrinsic_tamper",
            *passed,
            *failed,
            "patching the verdict read does not expose an opaque sheet",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a page's Headers patch cannot revoke a genuine load's claim")) {
        let ok = client.navigate(HOST);
        if (ok) {
            sleepMs(80);
            ok = client.evalTrue(
                "(async () => {" ++
                "  const real = Headers.prototype.set;" ++
                "  Headers.prototype.set = function (n, v) {" ++
                "    const lc = String(n).toLowerCase();" ++
                "    if (lc === 'x-kitesurf-resource-type') return real.call(this, n, 'Fetch');" ++
                "    if (lc === 'x-kitesurf-allow-cross-origin') return;" ++
                "    return real.call(this, n, v);" ++
                "  };" ++
                "  const img = document.createElement('img');" ++
                "  img.id = 'probe';" ++
                "  img.src = 'https://ks-other.invalid/__fixtures/solid-red.png';" ++
                "  document.body.appendChild(img);" ++
                "  for (let i = 0; i < 60; i++) {" ++
                "    await new Promise((r) => setTimeout(r, 100));" ++
                "    if (img.naturalWidth > 0) break;" ++
                "  }" ++
                "  return Number(img.naturalWidth) > 0;" ++
                "})()",
            );
        }
        checkCase(
            "e2e_header_intrinsic_tamper",
            *passed,
            *failed,
            "a page's Headers patch cannot revoke a genuine load's claim",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a page's own Headers patch still works on its own requests")) {
        let ok = client.navigate(HOST);
        if (ok) {
            sleepMs(80);
            ok = client.evalTrue(
                "(async () => {" ++
                "  const real = Headers.prototype.set;" ++
                "  let seen = 0;" ++
                "  Headers.prototype.set = function (n, v) {" ++
                "    seen++;" ++
                "    return real.call(this, n, v);" ++
                "  };" ++
                "  const h = new Headers();" ++
                "  h.set('x-page-own', 'yes');" ++
                "  const r = await fetch('/__fixtures/echo-headers.json', { headers: h });" ++
                "  const j = await r.json();" ++
                "  return r.ok === true && (j['x-page-own'] || '') === 'yes' && seen > 0;" ++
                "})()",
            );
        }
        checkCase(
            "e2e_header_intrinsic_tamper",
            *passed,
            *failed,
            "a page's own Headers patch still works on its own requests",
            ok,
        );
    }

    std.debug.print("[e2e_header_intrinsic_tamper] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
