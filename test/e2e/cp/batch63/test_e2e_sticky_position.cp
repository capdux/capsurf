import { CdpClient, checkCase, shouldRunCase } from "./batch63_helpers";

const STICKY_HTML: []const u8 =
    "<style>\n" ++
    "  body { margin: 0; font: 16px monospace; }\n" ++
    "  #port { height: 200px; overflow: auto; }\n" ++
    "  #pinned { position: sticky; top: 20px; height: 30px; background: #cfc; }\n" ++
    "  #cb { height: 120px; overflow: auto; }\n" ++
    "  #clamped { position: sticky; top: 0; height: 30px; background: #fcc; }\n" ++
    "  #page { position: sticky; top: 40px; height: 30px; background: #ccf; }\n" ++
    "  #hport { width: 200px; overflow-x: auto; overflow-y: hidden; }\n" ++
    "  #hrow { display: flex; width: 720px; }\n" ++
    "  #hpin { position: sticky; left: 10px; width: 50px; height: 30px; background: #ffc; flex: none; }\n" ++
    "  #ibport { display: inline-block; width: 150px; height: 100px; overflow: auto; }\n" ++
    "  #ibtall { height: 400px; }\n" ++
    "  #nport { height: 150px; overflow: auto; }\n" ++
    "  #nouter { position: sticky; top: 10px; height: 170px; background: #eef; }\n" ++
    "  #ninner { position: sticky; top: 30px; height: 20px; background: #fec; }\n" ++
    "  #sport { height: 200px; overflow: auto; }\n" ++
    "  #siv { position: sticky; bottom: 0; height: 30px; background: #cfe; }\n" ++
    "</style>\n" ++
    "<div id=\"port\">\n" ++
    "  <div style=\"height:50px\">spacer</div>\n" ++
    "  <div id=\"pinned\">pinned</div>\n" ++
    "  <div style=\"height:400px\">filler</div>\n" ++
    "</div>\n" ++
    "<div id=\"cb\">\n" ++
    "  <div id=\"clamped\">clamped</div>\n" ++
    "  <div style=\"height:60px\">short</div>\n" ++
    "  <div style=\"height:500px\">after</div>\n" ++
    "</div>\n" ++
    "<div style=\"height:100px\"></div>\n" ++
    "<div id=\"page\">page-sticky</div>\n" ++
    "<div style=\"height:1500px\">page filler</div>\n" ++
    "<div id=\"hport\">\n" ++
    "  <div id=\"hrow\">\n" ++
    "    <div style=\"width:70px; flex:none\">.</div>\n" ++
    "    <div id=\"hpin\">h</div>\n" ++
    "    <div style=\"width:600px; flex:none\">.</div>\n" ++
    "  </div>\n" ++
    "</div>\n" ++
    "<div id=\"ibport\"><div id=\"ibtall\">tall</div></div>\n" ++
    "<div id=\"nport\">\n" ++
    "  <div style=\"height:60px\">spacer</div>\n" ++
    "  <div id=\"nouter\">\n" ++
    "    <div id=\"ninner\">i</div>\n" ++
    "    <div style=\"height:150px\">inner filler</div>\n" ++
    "  </div>\n" ++
    "  <div style=\"height:400px\">after</div>\n" ++
    "</div>\n" ++
    "<div id=\"sport\">\n" ++
    "  <div style=\"height:300px\">s1</div>\n" ++
    "  <div id=\"siv\">siv</div>\n" ++
    "  <div style=\"height:300px\">s2</div>\n" ++
    "</div>";

fn checkRootScrollerOverflow(client: *CdpClient, fixture: []const u8): bool {
    let url_buf: [256]u8 = undefined;
    const url = std.fmt.bufPrint(&url_buf, "https://ks.invalid/__fixtures/{s}.html", .{fixture}) catch return false;
    if (!client.setViewport(800, 600)) return false;
    if (!client.gotoDomContentLoaded(url, 30000)) return false;
    return client.evalTrue(
        "(() => {\n" ++
        "  const mustGet = (id) => {\n" ++
        "    const el = document.getElementById(id);\n" ++
        "    if (!el) throw new Error('missing #' + id);\n" ++
        "    return el;\n" ++
        "  };\n" ++
        "  const y = () => Math.round(mustGet('head').getBoundingClientRect().y);\n" ++
        "  const rest = y();\n" ++
        "  window.scrollTo(0, 300);\n" ++
        "  const pinned = y();\n" ++
        "  window.scrollTo(0, 0);\n" ++
        "  const restAgain = y();\n" ++
        "  return rest === 100 && pinned === 25 && restAgain === 100;\n" ++
        "})()",
    );
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_sticky_position] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "position:sticky pins against its scrollport")) {
        let ok = client.setViewport(800, 600) && client.setContent(STICKY_HTML);
        if (ok) {
            ok = client.evalTrue(
                "(() => {\n" ++
                "  const mustGet = (id) => {\n" ++
                "    const el = document.getElementById(id);\n" ++
                "    if (!el) throw new Error('missing #' + id);\n" ++
                "    return el;\n" ++
                "  };\n" ++
                "  const y = (id) => Math.round(mustGet(id).getBoundingClientRect().y);\n" ++
                "  const port = mustGet('port');\n" ++
                "  const cb = mustGet('cb');\n" ++
                "  const rest = y('pinned');\n" ++
                "  port.scrollTop = 60;\n" ++
                "  const pinned = y('pinned');\n" ++
                "  port.scrollTop = 0;\n" ++
                "  const restAgain = y('pinned');\n" ++
                "  cb.scrollTop = 200;\n" ++
                "  const clamped = y('clamped') - y('cb');\n" ++
                "  cb.scrollTop = 0;\n" ++
                "  window.scrollTo(0, 300);\n" ++
                "  const pageScrolled = y('page');\n" ++
                "  window.scrollTo(0, 0);\n" ++
                "  const pageRest = y('page');\n" ++
                "  return rest === 50 && pinned === 20 && restAgain === 50 && clamped === 0 && pageScrolled === 120 && pageRest === 420;\n" ++
                "})()",
            );
        }
        if (ok) {
            ok = client.evalTrue(
                "(() => {\n" ++
                "  const port = document.getElementById('port');\n" ++
                "  port.scrollTop = 60;\n" ++
                "  const el = document.elementFromPoint(40, 30);\n" ++
                "  port.scrollTop = 0;\n" ++
                "  return (el ? el.id : 'none') === 'pinned';\n" ++
                "})()",
            );
        }
        checkCase("e2e_sticky_position", *passed, *failed, "position:sticky pins against its scrollport", ok);
    }

    if (shouldRunCase(case_filter, "sticky pins on both axes, nests, and follows the root scroller")) {
        let ok = client.setViewport(800, 600) && client.setContent(STICKY_HTML);
        if (ok) {
            ok = client.evalTrue(
                "(() => {\n" ++
                "  const mustGet = (id) => {\n" ++
                "    const el = document.getElementById(id);\n" ++
                "    if (!el) throw new Error('missing #' + id);\n" ++
                "    return el;\n" ++
                "  };\n" ++
                "  const relX = (id, port) => Math.round(mustGet(id).getBoundingClientRect().x - mustGet(port).getBoundingClientRect().x);\n" ++
                "  const relY = (id, port) => Math.round(mustGet(id).getBoundingClientRect().y - mustGet(port).getBoundingClientRect().y);\n" ++
                "  const hRest = relX('hpin', 'hport');\n" ++
                "  mustGet('hport').scrollLeft = 100;\n" ++
                "  const hPinned = relX('hpin', 'hport');\n" ++
                "  mustGet('hport').scrollLeft = 0;\n" ++
                "  mustGet('ibport').scrollTop = 50;\n" ++
                "  const ibScrollTop = mustGet('ibport').scrollTop;\n" ++
                "  const ibScrollHeight = mustGet('ibport').scrollHeight;\n" ++
                "  const nRest0 = relY('nouter', 'nport');\n" ++
                "  const nRest1 = relY('ninner', 'nport');\n" ++
                "  mustGet('nport').scrollTop = 100;\n" ++
                "  const nPinned0 = relY('nouter', 'nport');\n" ++
                "  const nPinned1 = relY('ninner', 'nport');\n" ++
                "  mustGet('nport').scrollTop = 0;\n" ++
                "  window.scrollTo(0, 500);\n" ++
                "  const pagePinned = Math.round(mustGet('page').getBoundingClientRect().y);\n" ++
                "  window.scrollTo(0, 0);\n" ++
                "  return hRest === 70 && hPinned === 10 && ibScrollTop === 50 && ibScrollHeight === 400 && nRest0 === 60 && nRest1 === 60 && nPinned0 === 10 && nPinned1 === 30 && pagePinned === 40;\n" ++
                "})()",
            );
        }
        if (ok) {
            ok = client.evalTrue(
                "(() => {\n" ++
                "  const sport = document.getElementById('sport');\n" ++
                "  const siv = document.getElementById('siv');\n" ++
                "  const rest = Math.round(siv.getBoundingClientRect().y - sport.getBoundingClientRect().y);\n" ++
                "  siv.scrollIntoView();\n" ++
                "  return rest === 170 && sport.scrollTop === 300;\n" ++
                "})()",
            );
        }
        checkCase(
            "e2e_sticky_position",
            *passed,
            *failed,
            "sticky pins on both axes, nests, and follows the root scroller",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "root-scroller sticky survives overflow on <html>")) {
        const ok = checkRootScrollerOverflow(*client, "sticky-root-overflow");
        checkCase(
            "e2e_sticky_position",
            *passed,
            *failed,
            "root-scroller sticky survives overflow on <html>",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "root-scroller sticky survives overflow on <body>")) {
        const ok = checkRootScrollerOverflow(*client, "sticky-body-overflow");
        checkCase(
            "e2e_sticky_position",
            *passed,
            *failed,
            "root-scroller sticky survives overflow on <body>",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a percentage height under min-height grows to content")) {
        let ok = client.setViewport(800, 600) && client.setContent(
            "<style>\n" ++
            "  body { margin: 0; min-height: 100vh; font: 16px monospace; }\n" ++
            "  #wrap { height: 100%; display: flex; flex-direction: column; }\n" ++
            "  #head { position: sticky; top: 0; height: 50px; background: #ccf; }\n" ++
            "</style>\n" ++
            "<div id=\"wrap\">\n" ++
            "  <div id=\"head\">head</div>\n" ++
            "  <div style=\"height:2000px\">filler</div>\n" ++
            "</div>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(() => {\n" ++
                "  const mustGet = (id) => document.getElementById(id);\n" ++
                "  const y = () => Math.round(mustGet('head').getBoundingClientRect().y);\n" ++
                "  const wrapHeight = Math.round(mustGet('wrap').getBoundingClientRect().height);\n" ++
                "  const rest = y();\n" ++
                "  window.scrollTo(0, 800);\n" ++
                "  const pinned = y();\n" ++
                "  window.scrollTo(0, 0);\n" ++
                "  return wrapHeight === 2050 && rest === 0 && pinned === 0;\n" ++
                "})()",
            );
        }
        checkCase(
            "e2e_sticky_position",
            *passed,
            *failed,
            "a percentage height under min-height grows to content",
            ok,
        );
    }

    std.debug.print("[e2e_sticky_position] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
