import { CdpClient, checkCase, shouldRunCase } from "./batch45_helpers";

const EUCKR_PAGE: []const u8 = "https://ks.invalid/__fixtures/euckr-form.html";
const UTF8_PAGE: []const u8 = "https://ks.invalid/__fixtures/form-echo";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_legacy_charset_url_encoding] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "an euc-kr document encodes hyperlink queries in euc-kr")) {
        const nav_ok = client.gotoLoad(EUCKR_PAGE, 30000);
        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const a = document.createElement('a');" ++
            "  const read = (href) => { a.href = href; return { search: a.search, pathname: a.pathname, href: a.href }; };" ++
            "  const got = {" ++
            "    characterSet: document.characterSet," ++
            "    charset: document.charset," ++
            "    hangul: read('https://example.com/?\\uAC00').search," ++
            "    unmappable: read('https://example.com/?\\u0100').search," ++
            "    path: read('https://example.com/\\uAC00?\\uAC00')," ++
            "    relative: read('?x=\\uAC00#\\uAC00').href," ++
            "    wss: read('wss://example.com/?\\uAC00').search," ++
            "    ascii: read('https://example.com/?a b').search," ++
            "  };" ++
            "  return got.characterSet === 'EUC-KR'" ++
            "    && got.charset === 'EUC-KR'" ++
            "    && got.hangul === '?%B0%A1'" ++
            "    && got.unmappable === '?%26%23256%3B'" ++
            "    && JSON.stringify(got.path) === JSON.stringify({ search: '?%B0%A1', pathname: '/%EA%B0%80', href: 'https://example.com/%EA%B0%80?%B0%A1' })" ++
            "    && got.relative === '" ++ EUCKR_PAGE ++ "?x=%B0%A1#%EA%B0%80'" ++
            "    && got.wss === '?%EA%B0%80'" ++
            "    && got.ascii === '?a%20b';" ++
            "})()",
        );
        checkCase(
            "e2e_legacy_charset_url_encoding",
            *passed,
            *failed,
            "an euc-kr document encodes hyperlink queries in euc-kr",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a same-origin iframe decodes and reports its response charset")) {
        const nav_ok = client.gotoLoad(EUCKR_PAGE, 30000);
        const ok = nav_ok && client.evalTrue(
            "(async () => {" ++
            "  const got = await new Promise((resolve) => {" ++
            "    const frame = document.createElement('iframe');" ++
            "    frame.onload = () => {" ++
            "      const child = frame.contentDocument;" ++
            "      resolve({" ++
            "        characterSet: child.characterSet," ++
            "        charset: child.charset," ++
            "        inputEncoding: child.inputEncoding," ++
            "        text: child.querySelector('#k')?.textContent ?? ''," ++
            "      });" ++
            "    };" ++
            "    frame.src = '/__fixtures/euckr-child.html';" ++
            "    document.body.appendChild(frame);" ++
            "  });" ++
            "  return JSON.stringify(got) === JSON.stringify({" ++
            "    characterSet: 'EUC-KR'," ++
            "    charset: 'EUC-KR'," ++
            "    inputEncoding: 'EUC-KR'," ++
            "    text: '\\uD55C\\uAD6D\\uC5B4'," ++
            "  });" ++
            "})()",
        );
        checkCase(
            "e2e_legacy_charset_url_encoding",
            *passed,
            *failed,
            "a same-origin iframe decodes and reports its response charset",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an iframe ignores <meta charset> labels the Encoding Standard doesn't know")) {
        const nav_ok = client.gotoLoad(UTF8_PAGE, 30000);
        const ok = nav_ok && client.evalTrue(
            "(async () => {" ++
            "  const bodies = [" ++
            "    '<meta charset=\"437\">x'," ++
            "    '<meta charset=\"utf-32\">x'," ++
            "    '<meta charset=\"iso-8859-8 visual\">x'," ++
            "    '<meta charset=\"bogus\"><meta charset=\"windows-1251\">x'," ++
            "    '<meta http-equiv=\"content-type\" content=\"text/html; charset=koi8-u\">x'," ++
            "  ];" ++
            "  const characterSetOf = (html) => new Promise((resolve, reject) => {" ++
            "    const frame = document.createElement('iframe');" ++
            "    const timer = setTimeout(() => reject(new Error('frame never loaded')), 10000);" ++
            "    frame.onload = () => {" ++
            "      clearTimeout(timer);" ++
            "      resolve(frame.contentDocument?.characterSet ?? 'no document');" ++
            "      frame.remove();" ++
            "    };" ++
            "    frame.src = URL.createObjectURL(new Blob([html], { type: 'text/html' }));" ++
            "    document.body.appendChild(frame);" ++
            "  });" ++
            "  const out = [];" ++
            "  for (const html of bodies) out.push(await characterSetOf(html));" ++
            "  return JSON.stringify(out) === JSON.stringify(['UTF-8', 'UTF-8', 'UTF-8', 'windows-1251', 'KOI8-U']);" ++
            "})()",
        );
        checkCase(
            "e2e_legacy_charset_url_encoding",
            *passed,
            *failed,
            "an iframe ignores <meta charset> labels the Encoding Standard doesn't know",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a POST form targeting an iframe sends its body to the frame")) {
        const nav_ok = client.gotoLoad(UTF8_PAGE, 30000);
        const ok = nav_ok && client.evalTrue(
            "(async () => {" ++
            "  const frame = document.createElement('iframe');" ++
            "  frame.name = 'sink';" ++
            "  document.body.appendChild(frame);" ++
            "  const form = document.createElement('form');" ++
            "  form.method = 'post';" ++
            "  form.action = '/__fixtures/form-echo?q=1';" ++
            "  form.target = 'sink';" ++
            "  const input = document.createElement('input');" ++
            "  input.name = 'user';" ++
            "  input.value = 'r\\u00fai';" ++
            "  form.appendChild(input);" ++
            "  document.body.appendChild(form);" ++
            "  await new Promise((resolve, reject) => {" ++
            "    const timer = setTimeout(() => reject(new Error('frame never loaded')), 10000);" ++
            "    frame.onload = () => { clearTimeout(timer); resolve(); };" ++
            "    form.submit();" ++
            "  });" ++
            "  const doc = frame.contentDocument;" ++
            "  const text = (id) => doc?.getElementById(id)?.textContent ?? null;" ++
            "  const got = {" ++
            "    method: text('method')," ++
            "    ctype: text('ctype')," ++
            "    body: text('body')," ++
            "    query: text('query')," ++
            "    pageUrl: location.href," ++
            "  };" ++
            "  return JSON.stringify(got) === JSON.stringify({" ++
            "    method: 'POST'," ++
            "    ctype: 'application/x-www-form-urlencoded'," ++
            "    body: 'user=r%C3%BAi'," ++
            "    query: '?q=1'," ++
            "    pageUrl: '" ++ UTF8_PAGE ++ "'," ++
            "  });" ++
            "})()",
        );
        checkCase(
            "e2e_legacy_charset_url_encoding",
            *passed,
            *failed,
            "a POST form targeting an iframe sends its body to the frame",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a GET form targeting an iframe navigates the frame with euc-kr entries")) {
        const nav_ok = client.gotoLoad(EUCKR_PAGE, 30000);
        const ok = nav_ok && client.evalTrue(
            "(async () => {" ++
            "  const frame = document.querySelector('iframe[name=\"sink\"]');" ++
            "  if (!(frame instanceof HTMLIFrameElement)) return false;" ++
            "  const submit = (acceptCharset) => new Promise((resolve, reject) => {" ++
            "    const form = document.createElement('form');" ++
            "    form.target = 'sink';" ++
            "    if (acceptCharset !== null) form.acceptCharset = acceptCharset;" ++
            "    const input = document.createElement('input');" ++
            "    input.name = 'q';" ++
            "    input.value = '\\uAC00 \\u0100';" ++
            "    form.appendChild(input);" ++
            "    const charset = document.createElement('input');" ++
            "    charset.type = 'hidden';" ++
            "    charset.name = '_charset_';" ++
            "    form.appendChild(charset);" ++
            "    document.body.appendChild(form);" ++
            "    const timer = setTimeout(() => reject(new Error('frame never loaded')), 10000);" ++
            "    frame.onload = () => {" ++
            "      clearTimeout(timer);" ++
            "      const cw = frame.contentWindow;" ++
            "      if (!cw) reject(new Error('sink iframe has no window'));" ++
            "      else resolve(cw.location.search);" ++
            "    };" ++
            "    form.submit();" ++
            "    form.remove();" ++
            "  });" ++
            "  const got = {" ++
            "    documentCharset: await submit(null)," ++
            "    bogusThenUtf8: await submit('bogus utf-8')," ++
            "    pageUrl: location.href," ++
            "  };" ++
            "  return got.documentCharset === '?q=%B0%A1+%26%23256%3B&_charset_=EUC-KR'" ++
            "    && got.bogusThenUtf8 === '?q=%EA%B0%80+%C4%80&_charset_=UTF-8'" ++
            "    && got.pageUrl === '" ++ EUCKR_PAGE ++ "';" ++
            "})()",
        );
        checkCase(
            "e2e_legacy_charset_url_encoding",
            *passed,
            *failed,
            "a GET form targeting an iframe navigates the frame with euc-kr entries",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a GET form into an iframe at about:blank keeps a same-origin document")) {
        const nav_ok = client.gotoLoad(EUCKR_PAGE, 30000);
        const ok = nav_ok && client.evalTrue(
            "(async () => {" ++
            "  const got = await new Promise((resolve, reject) => {" ++
            "    const frame = document.querySelector('iframe[name=\"sink\"]');" ++
            "    if (!(frame instanceof HTMLIFrameElement)) { reject(new Error('sink iframe missing')); return; }" ++
            "    const form = document.createElement('form');" ++
            "    form.target = 'sink';" ++
            "    form.action = 'about:blank';" ++
            "    const input = document.createElement('input');" ++
            "    input.name = 'a';" ++
            "    input.value = '1';" ++
            "    form.appendChild(input);" ++
            "    document.body.appendChild(form);" ++
            "    frame.onload = () => {" ++
            "      const cw = frame.contentWindow;" ++
            "      if (!cw) { reject(new Error('sink iframe has no window')); return; }" ++
            "      resolve({ search: cw.location.search, hasDocument: frame.contentDocument !== null });" ++
            "    };" ++
            "    form.submit();" ++
            "  });" ++
            "  return JSON.stringify(got) === JSON.stringify({ search: '?a=1', hasDocument: true });" ++
            "})()",
        );
        checkCase(
            "e2e_legacy_charset_url_encoding",
            *passed,
            *failed,
            "a GET form into an iframe at about:blank keeps a same-origin document",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a link click navigates with the query in euc-kr")) {
        let ok = client.gotoLoad(EUCKR_PAGE, 30000);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const a = document.createElement('a');" ++
                "  a.id = 'go';" ++
                "  a.href = '?q=\\uAC00';" ++
                "  a.textContent = 'go';" ++
                "  a.style.cssText = 'display:block;width:100px;height:40px';" ++
                "  document.body.prepend(a);" ++
                "  return true;" ++
                "})()",
            );
        }
        if (ok) {
            client.clearEvents();
            ok = client.clickSelector("#go") && client.waitForLoad(15000);
        }
        if (ok) {
            ok = client.evalTrue("location.href === '" ++ EUCKR_PAGE ++ "?q=%B0%A1'");
        }
        checkCase(
            "e2e_legacy_charset_url_encoding",
            *passed,
            *failed,
            "a link click navigates with the query in euc-kr",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "responseText decodes in the response's charset")) {
        const nav_ok = client.gotoLoad(EUCKR_PAGE, 30000);
        const ok = nav_ok && client.evalTrue(
            "(async () => {" ++
            "  const text = await new Promise((resolve, reject) => {" ++
            "    const xhr = new XMLHttpRequest();" ++
            "    xhr.open('GET', '/__fixtures/euckr-child.html');" ++
            "    xhr.onload = () => resolve(xhr.responseText);" ++
            "    xhr.onerror = () => reject(new Error('xhr failed'));" ++
            "    xhr.send();" ++
            "  });" ++
            "  return typeof text === 'string' && text.includes('\\uD55C\\uAD6D\\uC5B4');" ++
            "})()",
        );
        checkCase(
            "e2e_legacy_charset_url_encoding",
            *passed,
            *failed,
            "responseText decodes in the response's charset",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a utf-8 document keeps utf-8 queries")) {
        const set_ok = client.setContent("<a href='https://example.com/?\u{00e9}'>x</a>");
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const anchor = document.querySelector('a');" ++
            "  if (!(anchor instanceof HTMLAnchorElement)) return false;" ++
            "  return document.characterSet === 'UTF-8' && anchor.search === '?%C3%A9';" ++
            "})()",
        );
        checkCase(
            "e2e_legacy_charset_url_encoding",
            *passed,
            *failed,
            "a utf-8 document keeps utf-8 queries",
            ok,
        );
    }

    std.debug.print("[e2e_legacy_charset_url_encoding] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
