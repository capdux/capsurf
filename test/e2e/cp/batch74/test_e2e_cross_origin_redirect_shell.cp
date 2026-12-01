import { CdpClient, checkCase, shouldRunCase } from "./batch74_helpers";

const HOST: []const u8 = "https://ks.invalid/__fixtures/lifecycle.html";
const NAV_REDIRECT: []const u8 = "https://ks-other.invalid/__fixtures/loud-redirect?to=%2F__fixtures%2Flifecycle.html";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_cross_origin_redirect_shell] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a cross-origin redirect hands back only status and Location")) {
        const nav_ok = client.gotoDomContentLoaded(HOST, 30000);
        const ok = nav_ok && client.evalTrue(
            "(async () => {" ++
            "  const SECRET = 'kitesurf-cross-origin-secret';" ++
            "  const LOUD = 'https://ks-other.invalid/__fixtures/loud-redirect';" ++
            "  const url = LOUD + '?to=' + encodeURIComponent('/__fixtures/status-204');" ++
            "  const seen = { manual: null, followed: null };" ++
            "  try {" ++
            "    const r = await fetch(url, { mode: 'no-cors', redirect: 'manual' });" ++
            "    const names = [];" ++
            "    r.headers.forEach((_v, k) => names.push(k));" ++
            "    seen.manual = {" ++
            "      type: r.type," ++
            "      headerNames: names.sort()," ++
            "      body: await r.text()," ++
            "      secretHeader: r.headers.get('x-secret-hop-header')," ++
            "      setCookie: r.headers.get('set-cookie')," ++
            "      location: r.headers.get('location')," ++
            "    };" ++
            "  } catch (e) { seen.manual = { threw: String(e) }; }" ++
            "  try {" ++
            "    const r = await fetch(url, { mode: 'no-cors' });" ++
            "    seen.followed = { type: r.type, status: r.status, ok: true };" ++
            "  } catch (e) { seen.followed = { threw: String(e) }; }" ++
            "  return seen.manual.threw === undefined" ++
            "    && seen.manual.body === ''" ++
            "    && seen.manual.secretHeader === null" ++
            "    && seen.manual.setCookie === null" ++
            "    && !JSON.stringify(seen.manual).includes(SECRET)" ++
            "    && seen.manual.type === 'opaqueredirect'" ++
            "    && JSON.stringify(seen.manual.headerNames) === '[]'" ++
            "    && seen.followed.threw === undefined" ++
            "    && seen.followed.ok === true" ++
            "    && seen.followed.type === 'opaque'" ++
            "    && seen.followed.status === 0;" ++
            "})()",
        );
        checkCase(
            "e2e_cross_origin_redirect_shell",
            *passed,
            *failed,
            "a cross-origin redirect hands back only status and Location",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "page hooks never observe a cross-origin redirect target")) {
        const nav_ok = client.gotoDomContentLoaded(HOST, 30000);
        const ok = nav_ok && client.evalTrue(
            "(async () => {" ++
            "  const SECRET = 'kitesurf-cross-origin-secret';" ++
            "  const LOUD = 'https://ks-other.invalid/__fixtures/loud-redirect';" ++
            "  const SAME = 'https://ks.invalid/__fixtures/loud-redirect';" ++
            "  const TERMINAL = 'https://ks-other.invalid/__fixtures/no-acao-secret.json?code=' + SECRET;" ++
            "  const seen = [];" ++
            "  const counts = { status: 0, headers: 0, url: 0, text: 0, console: 0 };" ++
            "  const native = {" ++
            "    status: Object.getOwnPropertyDescriptor(Response.prototype, 'status').get," ++
            "    headers: Object.getOwnPropertyDescriptor(Response.prototype, 'headers').get," ++
            "    url: Object.getOwnPropertyDescriptor(Response.prototype, 'url').get," ++
            "    text: Response.prototype.text," ++
            "  };" ++
            "  const saved = {" ++
            "    status: Object.getOwnPropertyDescriptor(Response.prototype, 'status')," ++
            "    headers: Object.getOwnPropertyDescriptor(Response.prototype, 'headers')," ++
            "    url: Object.getOwnPropertyDescriptor(Response.prototype, 'url')," ++
            "    text: Response.prototype.text," ++
            "    consoleError: console.error," ++
            "  };" ++
            "  const note = (channel, value) => {" ++
            "    const text = String(value === null || value === undefined ? '' : value);" ++
            "    if (text.includes(SECRET)) seen.push(channel + ':' + text);" ++
            "  };" ++
            "  const hookGetter = (name) => {" ++
            "    Object.defineProperty(Response.prototype, name, {" ++
            "      configurable: true," ++
            "      enumerable: true," ++
            "      get() {" ++
            "        counts[name] += 1;" ++
            "        try { note(name, native.headers.call(this).get('location')); } catch {}" ++
            "        return native[name].call(this);" ++
            "      }," ++
            "    });" ++
            "  };" ++
            "  let result = { installed: false };" ++
            "  try {" ++
            "    hookGetter('status');" ++
            "    hookGetter('headers');" ++
            "    hookGetter('url');" ++
            "    Response.prototype.text = async function text() {" ++
            "      counts.text += 1;" ++
            "      const body = await native.text.call(this);" ++
            "      note('text', body);" ++
            "      return body;" ++
            "    };" ++
            "    console.error = (...args) => {" ++
            "      counts.console += 1;" ++
            "      note('console', args.join(' '));" ++
            "    };" ++
            "    const probes = {};" ++
            "    const url = LOUD + '?to=' + encodeURIComponent(TERMINAL);" ++
            "    const rows = { manual: { mode: 'no-cors', redirect: 'manual' }, follow: {} };" ++
            "    for (const [name, init] of Object.entries(rows)) {" ++
            "      try {" ++
            "        const r = await fetch(url, { credentials: 'include', ...init });" ++
            "        probes[name] = { type: r.type, status: r.status, location: r.headers.get('location') };" ++
            "      } catch (e) { probes[name] = { threw: String(e) }; }" ++
            "    }" ++
            "    const control = await fetch(SAME + '?to=' + encodeURIComponent('/__fixtures/status-204'));" ++
            "    await control.text();" ++
            "    console.error('hook-control');" ++
            "    result = { installed: true, seen, counts, probes, status: control.status };" ++
            "  } finally {" ++
            "    Object.defineProperty(Response.prototype, 'status', saved.status);" ++
            "    Object.defineProperty(Response.prototype, 'headers', saved.headers);" ++
            "    Object.defineProperty(Response.prototype, 'url', saved.url);" ++
            "    Response.prototype.text = saved.text;" ++
            "    console.error = saved.consoleError;" ++
            "  }" ++
            "  return result.installed === true" ++
            "    && result.status === 204" ++
            "    && result.counts.status > 0" ++
            "    && result.counts.text > 0" ++
            "    && result.counts.console > 0" ++
            "    && result.probes.manual?.type === 'opaqueredirect'" ++
            "    && result.probes.manual?.location === null" ++
            "    && JSON.stringify(result.probes.follow).includes('Failed to fetch')" ++
            "    && JSON.stringify(result.seen) === '[]';" ++
            "})()",
        );
        checkCase(
            "e2e_cross_origin_redirect_shell",
            *passed,
            *failed,
            "page hooks never observe a cross-origin redirect target",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "the document navigate still reads Set-Cookie off a cross-origin 302")) {
        const nav_ok = client.gotoDomContentLoaded(NAV_REDIRECT, 30000);
        let ok = false;
        if (nav_ok) {
            if (cookies_res := client.send("Network.getCookies", "{}") catch null) {
                defer alloc.free(cookies_res);
                ok = std.mem.indexOf(u8, cookies_res, "\"name\":\"hopsession\"") != null &&
                    std.mem.indexOf(u8, cookies_res, "\"value\":\"kitesurf-cross-origin-secret\"") != null;
            }
        }
        checkCase(
            "e2e_cross_origin_redirect_shell",
            *passed,
            *failed,
            "the document navigate still reads Set-Cookie off a cross-origin 302",
            ok,
        );
    }

    std.debug.print("[e2e_cross_origin_redirect_shell] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
