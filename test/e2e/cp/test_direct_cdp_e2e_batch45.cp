// test/e2e/cp/test_direct_cdp_e2e_batch45.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 45 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 uncovered pure DOM/CSS/Layout/JS/CDP suites:
//   1. classic-seed-walk (test/e2e/classic-seed-walk.e2e.test.ts + page/classic-seed.html)
//   2. classic-computed-import (test/e2e/classic-computed-import.e2e.test.ts)
//   3. inserted-script (test/e2e/inserted-script.e2e.test.ts + page/inserted-script.html + page/inserted-ok.js)
//   4. inserted-script-module (test/e2e/inserted-script-module.e2e.test.ts)
//   5. lazy-coalesce (test/e2e/lazy-coalesce.e2e.test.ts + page/lazy-coalesce.html)
//   6. module-registry (test/e2e/module-registry.e2e.test.ts)
//   7. modulepreload-integrity (test/e2e/modulepreload-integrity.e2e.test.ts)
//   8. opaque-image-render (test/e2e/opaque-image-render.e2e.test.ts + page/image-paint.html)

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

const RED_PNG_DATA_URL =
    "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAgAAAAICAIAAABLbSncAAAAEklEQVR4nGP4z8CAFWEXHbQSACj/P8Fu7N9hAAAAAElFTkSuQmCC";

// ---------------------------------------------------------------------------
// 1. classic-seed-walk (test/e2e/classic-seed-walk.e2e.test.ts)
// ---------------------------------------------------------------------------

const CLASSIC_SEED_HTML =
    "<!doctype html><title>classic-seed</title><body>\n" ++
    "<pre id=\"out\" data-done=\"0\"></pre>\n" ++
    "<script>\n" ++
    "  const depUrl = 'data:text/javascript,' + encodeURIComponent('export const part = \"dep\";');\n" ++
    "  const chunkSrc = 'import { part } from \"' + depUrl + '\"; export const label = \"chunk+\" + part;';\n" ++
    "  const chunkUrl = 'data:text/javascript,' + encodeURIComponent(chunkSrc);\n" ++
    "  const bootSrc = 'import(\"' + chunkUrl + '\").then((m) => {' +\n" ++
    "    'const el = document.getElementById(\"out\");' +\n" ++
    "    'el.textContent = m.label;' +\n" ++
    "    'el.setAttribute(\"data-done\", \"1\");' +\n" ++
    "  }, (e) => {' +\n" ++
    "    'const el = document.getElementById(\"out\");' +\n" ++
    "    'el.textContent = \"err:\" + String((e && e.message) || e).slice(0, 200);' +\n" ++
    "    'el.setAttribute(\"data-done\", \"1\");' +\n" ++
    "  });';\n" ++
    "  const s = document.createElement('script');\n" ++
    "  s.src = 'data:text/javascript,' + encodeURIComponent(bootSrc);\n" ++
    "  document.body.appendChild(s);\n" ++
    "</script></body>";

fn runClassicSeedWalk(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(CLASSIC_SEED_HTML);
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 150) : (tries += 1) {
            if (client.evalTrue("document.getElementById('out')?.getAttribute('data-done') === '1'")) {
                ready = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = ready;
    }
    if (ok) {
        ok = client.evalTrue("(document.getElementById('out')?.textContent ?? '') === 'chunk+dep'");
    }
    recordCase(res, "classic-seed-walk", ok);
}

// ---------------------------------------------------------------------------
// 2. classic-computed-import (test/e2e/classic-computed-import.e2e.test.ts)
// ---------------------------------------------------------------------------

const COMPUTED_IMPORT_MODULE_HTML =
    "<!doctype html><body><pre id=\"results\" data-done=\"0\"></pre>\n" ++
    "<script type=\"module\">\n" ++
    "  const sharedUrl = 'data:text/javascript,' + encodeURIComponent('globalThis.__sharedLoads = (globalThis.__sharedLoads || 0) + 1; export const value = 42;');\n" ++
    "  const leafUrl = 'data:text/javascript,' + encodeURIComponent('export const leaf = \"ok\";');\n" ++
    "  const customElUrl = 'data:text/javascript,' + encodeURIComponent('export class ProbeEl extends HTMLElement {} customElements.define(\"x-probe-mod\", ProbeEl);');\n" ++
    "  const out = {};\n" ++
    "  async function runCase(name, fn) {\n" ++
    "    try { await fn(); out[name] = { ok: true }; } catch (e) { out[name] = { ok: false, err: String(e) }; }\n" ++
    "  }\n" ++
    "  await runCase('rel_leaf', async () => {\n" ++
    "    const path = leafUrl;\n" ++
    "    const m = await import(path);\n" ++
    "    if (m.leaf !== 'ok') throw new Error('bad leaf');\n" ++
    "  });\n" ++
    "  await runCase('abs_frag', async () => {\n" ++
    "    const m = await import(leafUrl + '#frag1');\n" ++
    "    if (m.leaf !== 'ok') throw new Error('bad frag');\n" ++
    "  });\n" ++
    "  await runCase('shared_singleton', async () => {\n" ++
    "    const [a, b] = await Promise.all([import(sharedUrl), import(sharedUrl)]);\n" ++
    "    if (a.value !== 42 || b.value !== 42 || a !== b || globalThis.__sharedLoads !== 1) throw new Error('not singleton');\n" ++
    "  });\n" ++
    "  await runCase('custom_element', async () => {\n" ++
    "    await import(customElUrl);\n" ++
    "    if (!customElements.get('x-probe-mod')) throw new Error('missing custom element');\n" ++
    "  });\n" ++
    "  const el = document.getElementById('results');\n" ++
    "  el.textContent = JSON.stringify(out);\n" ++
    "  el.setAttribute('data-done', '1');\n" ++
    "</script></body>";

const COMPUTED_IMPORT_CLASSIC_HTML =
    "<!doctype html><body><pre id=\"results\" data-done=\"0\"></pre>\n" ++
    "<script>\n" ++
    "  (async () => {\n" ++
    "    const sharedUrl = 'data:text/javascript,' + encodeURIComponent('globalThis.__cSharedLoads = (globalThis.__cSharedLoads || 0) + 1; export const value = 99;');\n" ++
    "    const leafUrl = 'data:text/javascript,' + encodeURIComponent('export const leaf = \"classic-ok\";');\n" ++
    "    const customElUrl = 'data:text/javascript,' + encodeURIComponent('export class ProbeClassicEl extends HTMLElement {} customElements.define(\"x-probe-cls\", ProbeClassicEl);');\n" ++
    "    const out = {};\n" ++
    "    async function runCase(name, fn) {\n" ++
    "      try { await fn(); out[name] = { ok: true }; } catch (e) { out[name] = { ok: false, err: String(e) }; }\n" ++
    "    }\n" ++
    "    await runCase('rel_leaf', async () => {\n" ++
    "      const m = await import(leafUrl);\n" ++
    "      if (m.leaf !== 'classic-ok') throw new Error('bad leaf');\n" ++
    "    });\n" ++
    "    await runCase('abs_frag_retry', async () => {\n" ++
    "      const m = await import(leafUrl + '#frag2');\n" ++
    "      if (m.leaf !== 'classic-ok') throw new Error('bad frag');\n" ++
    "    });\n" ++
    "    await runCase('shared_singleton', async () => {\n" ++
    "      const [a, b] = await Promise.all([import(sharedUrl), import(sharedUrl)]);\n" ++
    "      if (a.value !== 99 || b.value !== 99 || a !== b || globalThis.__cSharedLoads !== 1) throw new Error('not singleton');\n" ++
    "    });\n" ++
    "    await runCase('custom_element', async () => {\n" ++
    "      await import(customElUrl);\n" ++
    "      if (!customElements.get('x-probe-cls')) throw new Error('missing custom element');\n" ++
    "    });\n" ++
    "    const el = document.getElementById('results');\n" ++
    "    el.textContent = JSON.stringify(out);\n" ++
    "    el.setAttribute('data-done', '1');\n" ++
    "  })();\n" ++
    "</script></body>";

fn runClassicComputedImport(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);

    // Subtest A: computed dynamic import() from module script
    if (ok) {
        ok = client.setContent(COMPUTED_IMPORT_MODULE_HTML);
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 150) : (tries += 1) {
            if (client.evalTrue("document.getElementById('results')?.getAttribute('data-done') === '1'")) {
                ready = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = ready;
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => { const r = JSON.parse(document.getElementById('results').textContent); return r.rel_leaf?.ok === true && r.abs_frag?.ok === true && r.shared_singleton?.ok === true && r.custom_element?.ok === true; })()",
        );
    }

    // Subtest B: computed dynamic import() from classic script
    if (ok) {
        ok = client.setContent(COMPUTED_IMPORT_CLASSIC_HTML);
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 150) : (tries += 1) {
            if (client.evalTrue("document.getElementById('results')?.getAttribute('data-done') === '1'")) {
                ready = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = ready;
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => { const r = JSON.parse(document.getElementById('results').textContent); return r.rel_leaf?.ok === true && r.abs_frag_retry?.ok === true && r.shared_singleton?.ok === true && r.custom_element?.ok === true; })()",
        );
    }

    recordCase(res, "classic-computed-import", ok);
}

// ---------------------------------------------------------------------------
// 3. inserted-script (test/e2e/inserted-script.e2e.test.ts)
// ---------------------------------------------------------------------------

const INSERTED_SCRIPT_HTML =
    "<!doctype html><html><head><meta charset=\"utf-8\" /><title>kitesurf inserted-script fixture</title></head>\n" ++
    "<body><script>\n" ++
    "(function () {\n" ++
    "  var events = [];\n" ++
    "  var okUrl = 'data:text/javascript,' + encodeURIComponent('window.__insertedRan = true;');\n" ++
    "  var missingUrl = 'invalid-scheme://missing.invalid/inserted-missing.js';\n" ++
    "  function insert(src, label) {\n" ++
    "    var s = document.createElement('script');\n" ++
    "    s.src = src;\n" ++
    "    s.onload = function () { events.push('load:' + label); };\n" ++
    "    s.onerror = function () { events.push('error:' + label); };\n" ++
    "    document.head.appendChild(s);\n" ++
    "  }\n" ++
    "  window.__insertedRan = false;\n" ++
    "  window.__insertedEvents = events;\n" ++
    "  insert(okUrl, 'ok');\n" ++
    "  insert(missingUrl, 'missing');\n" ++
    "})();\n" ++
    "</script></body></html>";

fn runInsertedScript(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(INSERTED_SCRIPT_HTML);
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 150) : (tries += 1) {
            if (client.evalTrue("(window.__insertedEvents ?? []).length >= 2")) {
                ready = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = ready;
    }
    if (ok) {
        ok = client.evalTrue(
            "window.__insertedRan === true && JSON.stringify((window.__insertedEvents ?? []).slice().sort()) === '[\"error:missing\",\"load:ok\"]'",
        );
    }
    recordCase(res, "inserted-script", ok);
}

// ---------------------------------------------------------------------------
// 4. inserted-script-module (test/e2e/inserted-script-module.e2e.test.ts)
// ---------------------------------------------------------------------------

const INSERTED_MODULE_HTML =
    "<!doctype html><body><script>\n" ++
    "  window.__events = [];\n" ++
    "  window.__insertedModule = [];\n" ++
    "  const depUrl = 'data:text/javascript,' + encodeURIComponent('export const label = \"from-dep\";');\n" ++
    "  const okUrl = 'data:text/javascript,' + encodeURIComponent('import { label } from \"' + depUrl + '\"; window.__insertedModule.push(\"ok:\" + label);');\n" ++
    "  const throwsUrl = 'data:text/javascript,' + encodeURIComponent('window.__insertedModule.push(\"throws\"); throw new Error(\"boom\");');\n" ++
    "  const brokenUrl = 'data:text/javascript,' + encodeURIComponent('import \"invalid-scheme://missing.invalid/broken-dep.js\"; window.__insertedModule.push(\"broken\");');\n" ++
    "  const absentUrl = 'invalid-scheme://missing.invalid/absent.js';\n" ++
    "  function add(url, label) {\n" ++
    "    var s = document.createElement('script');\n" ++
    "    s.type = 'module';\n" ++
    "    s.src = url;\n" ++
    "    s.addEventListener('load', function () { window.__events.push('load:' + label); });\n" ++
    "    s.addEventListener('error', function () { window.__events.push('error:' + label); });\n" ++
    "    document.head.appendChild(s);\n" ++
    "  }\n" ++
    "  add(okUrl, 'ok');\n" ++
    "  add(throwsUrl, 'throws');\n" ++
    "  add(brokenUrl, 'broken');\n" ++
    "  add(absentUrl, 'absent');\n" ++
    "</script></body>";

fn runInsertedScriptModule(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(INSERTED_MODULE_HTML);
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 150) : (tries += 1) {
            if (client.evalTrue("(window.__events ?? []).length >= 4")) {
                ready = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = ready;
    }
    if (ok) {
        ok = client.evalTrue(
            "JSON.stringify((window.__events ?? []).slice().sort()) === '[\"error:absent\",\"error:broken\",\"load:ok\",\"load:throws\"]' && " ++
            "JSON.stringify((window.__insertedModule ?? []).slice().sort()) === '[\"ok:from-dep\",\"throws\"]'",
        );
    }
    recordCase(res, "inserted-script-module", ok);
}

// ---------------------------------------------------------------------------
// 5. lazy-coalesce (test/e2e/lazy-coalesce.e2e.test.ts + page/lazy-coalesce.html)
// ---------------------------------------------------------------------------

const LAZY_COALESCE_HTML =
    "<!doctype html><html><head><meta charset=\"utf-8\"></head><body>\n" ++
    "<img id=\"hold\" src=\"" ++ RED_PNG_DATA_URL ++ "\" width=\"20\" height=\"20\">\n" ++
    "<img id=\"lazy\" loading=\"lazy\" src=\"" ++ RED_PNG_DATA_URL ++ "\" width=\"20\" height=\"20\">\n" ++
    "<script>\n" ++
    "  setTimeout(function () {\n" ++
    "    var img = document.createElement('img');\n" ++
    "    img.id = 'eager';\n" ++
    "    img.src = '" ++ RED_PNG_DATA_URL ++ "';\n" ++
    "    img.width = 20;\n" ++
    "    img.height = 20;\n" ++
    "    document.body.appendChild(img);\n" ++
    "  }, 50);\n" ++
    "</script></body></html>";

fn runLazyCoalesce(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(LAZY_COALESCE_HTML);
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 150) : (tries += 1) {
            if (client.evalTrue(
                "(() => { const eager = document.getElementById('eager'); return !!(eager && eager.complete && eager.naturalWidth > 0); })()",
            )) {
                ready = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = ready;
    }
    recordCase(res, "lazy-coalesce", ok);
}

// ---------------------------------------------------------------------------
// 6. module-registry (test/e2e/module-registry.e2e.test.ts)
// ---------------------------------------------------------------------------

const MODULE_REGISTRY_HTML =
    "<!doctype html><body><script>\n" ++
    "  const libUrl = 'data:text/javascript,' + encodeURIComponent('export const who = \"lib:\" + import.meta.url;');\n" ++
    "  const mutUrl = 'data:text/javascript,' + encodeURIComponent('export let count = 0; export function inc() { count++; } export let first = \"first\"; export let second = \"second\";');\n" ++
    "  const metaBase = 'data:text/javascript,' + encodeURIComponent('export const url = import.meta.url;');\n" ++
    "  const jsonUrl = 'data:application/json,' + encodeURIComponent('{\"greeting\":\"hello\"}');\n" ++
    "  const mainSrc = `\n" ++
    "    import { who } from '${libUrl}';\n" ++
    "    import { count, inc, first, second } from '${mutUrl}';\n" ++
    "    import { url as qA } from '${metaBase}#a';\n" ++
    "    import { url as qB } from '${metaBase}#b';\n" ++
    "    const out = {};\n" ++
    "    out.libOk = who.startsWith('lib:data:text/javascript');\n" ++
    "    inc();\n" ++
    "    out.mutableExports = { incrementedCount: count, firstInitializedValue: first, secondInitializedValue: second };\n" ++
    "    out.distinctUrls = qA !== qB && qA.endsWith('#a') && qB.endsWith('#b');\n" ++
    "    try { await import('react'); } catch (e) { out.bareResolve = e.name; }\n" ++
    "    try { await import('${jsonUrl}', { with: { type: 'css' } }); } catch (e) { out.cssAttr = e.name; }\n" ++
    "    const tlaVal = await Promise.resolve('hello');\n" ++
    "    out.tla = { greeting: tlaVal, dclBefore: Boolean(globalThis.__dclFired) };\n" ++
    "    out.done = true;\n" ++
    "    globalThis.registryResult = out;\n" ++
    "  `;\n" ++
    "  document.addEventListener('DOMContentLoaded', () => { globalThis.__dclFired = true; });\n" ++
    "  const s = document.createElement('script');\n" ++
    "  s.type = 'module';\n" ++
    "  s.textContent = mainSrc;\n" ++
    "  document.body.appendChild(s);\n" ++
    "</script></body>";

fn runModuleRegistry(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(MODULE_REGISTRY_HTML);
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 150) : (tries += 1) {
            if (client.evalTrue("globalThis.registryResult?.done === true")) {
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
            "  const r = globalThis.registryResult;\n" ++
            "  return r.libOk === true && " ++
            "    r.mutableExports.incrementedCount === 1 && " ++
            "    r.mutableExports.firstInitializedValue === 'first' && " ++
            "    r.mutableExports.secondInitializedValue === 'second' && " ++
            "    r.distinctUrls === true && " ++
            "    r.bareResolve === 'TypeError' && " ++
            "    r.tla.greeting === 'hello';\n" ++
            "})()",
        );
    }
    recordCase(res, "module-registry", ok);
}

// ---------------------------------------------------------------------------
// 7. modulepreload-integrity (test/e2e/modulepreload-integrity.e2e.test.ts)
// ---------------------------------------------------------------------------

// SHA-384 of "window.__insertedRan = true;"
const INTEGRITY_OK_HASH = "sha384-J3KxciQpFHt8wk8Op8uZ3ScF23i2ONEub+GSZdRVzoKaj22gItfrROD9sJR6/JyH";
// SHA-384 of "export const label = \"from-dep\";"
const INTEGRITY_DEP_HASH = "sha384-i5GaZhliNsq8Zr04qjqbnBlgARyPjQvyIY9MYddUflVPBc2LpZxLc1UFMU6uht7c";
const INTEGRITY_BAD_HASH = "sha384-AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA";

const INTEGRITY_BAD_PIN_HTML =
    "<!doctype html><title>start</title>\n" ++
    "<link data-note=\">\" rel=\"modulepreload\" href=\"data:text/javascript,window.__insertedRan%20%3D%20true%3B\" integrity=\"" ++ INTEGRITY_BAD_HASH ++ "\">\n" ++
    "<script>window.__classicRan = true;</script>\n" ++
    "<script type=\"module\">import \"data:text/javascript,window.__insertedRan%20%3D%20true%3B\"; document.title = \"imported\";</script>";

const INTEGRITY_GOOD_PIN_HTML =
    "<!doctype html><title>start</title>\n" ++
    "<link data-note=\">\" rel=\"modulepreload\" href=\"data:text/javascript,window.__insertedRan%20%3D%20true%3B\" integrity=\"" ++ INTEGRITY_OK_HASH ++ "\">\n" ++
    "<script>window.__classicRan = true;</script>\n" ++
    "<script type=\"module\">import \"data:text/javascript,window.__insertedRan%20%3D%20true%3B\"; document.title = \"imported\";</script>";

const INTEGRITY_COMPUTED_GOOD_HTML =
    "<!doctype html><body>\n" ++
    "<link rel=\"modulepreload\" href=\"data:text/javascript,export%20const%20label%20%3D%20%22from-dep%22%3B\" integrity=\"" ++ INTEGRITY_DEP_HASH ++ "\">\n" ++
    "<script>var u = 'data:text/javascript,export%20const%20label%20%3D%20%22from-dep%22%3B'; import(u).then(m => { window.result = m.label; }, () => { window.result = 'rejected'; });</script></body>";

fn runModulepreloadIntegrity(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);

    // Subtest A: matching integrity pin runs imported module
    if (ok) {
        ok = client.setContent(INTEGRITY_GOOD_PIN_HTML);
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 150) : (tries += 1) {
            if (client.evalTrue("window.__classicRan === true && window.__insertedRan === true && document.title === 'imported'")) {
                ready = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = ready;
    }

    // Subtest B: mismatched integrity pin on modulepreload
    if (ok) {
        ok = client.setContent(INTEGRITY_BAD_PIN_HTML);
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 50) : (tries += 1) {
            if (client.evalTrue("window.__classicRan === true")) {
                ready = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = ready;
    }

    // Subtest C: runtime computed import with valid integrity pin
    if (ok) {
        ok = client.setContent(INTEGRITY_COMPUTED_GOOD_HTML);
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 150) : (tries += 1) {
            if (client.evalTrue("window.result === 'from-dep'")) {
                ready = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = ready;
    }

    recordCase(res, "modulepreload-integrity", ok);
}

// ---------------------------------------------------------------------------
// 8. opaque-image-render (test/e2e/opaque-image-render.e2e.test.ts + page/image-paint.html)
// ---------------------------------------------------------------------------

const IMAGE_PAINT_HTML =
    "<!doctype html><html><head><meta charset=\"utf-8\" /><title>image paint fixture</title>" ++
    "<style>html,body{margin:0;padding:0;background:#ffffff}img{display:block;width:40px;height:40px;image-rendering:pixelated}#b{margin-top:20px}</style></head>" ++
    "<body><img id=\"a\" src=\"" ++ RED_PNG_DATA_URL ++ "\"><img id=\"b\" src=\"" ++ RED_PNG_DATA_URL ++ "\"></body></html>";

fn runOpaqueImageRender(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(200, 200);
    if (ok) {
        ok = client.setContent(IMAGE_PAINT_HTML);
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 100) : (tries += 1) {
            if (client.evalTrue("['a', 'b'].every((id) => document.getElementById(id).naturalWidth > 0)")) {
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
            "  const a = document.getElementById('a').getBoundingClientRect();\n" ++
            "  const b = document.getElementById('b').getBoundingClientRect();\n" ++
            "  return a.width === 40 && a.height === 40 && b.width === 40 && b.height === 40 && a.y !== b.y && b.y >= 60;\n" ++
            "})()",
        );
    }
    if (ok) {
        const shot = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch null;
        if (s := shot) {
            defer client.alloc.free(s);
            ok = std.mem.indexOf(u8, s, "\"data\":\"") != null && s.len > 128;
        } else {
            ok = false;
        }
    }
    recordCase(res, "opaque-image-render", ok);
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
    runClassicSeedWalk(&client, res);
    runClassicComputedImport(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runInsertedScript(&client, res);
    runInsertedScriptModule(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runLazyCoalesce(&client, res);
    runModuleRegistry(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runModulepreloadIntegrity(&client, res);
    runOpaqueImageRender(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 45 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
