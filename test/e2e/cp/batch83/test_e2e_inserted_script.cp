import {
    CdpClient,
    checkCase,
    closeFd,
    nowMs,
    openLocalServerSocket,
    pollAccept,
    readFd,
    shouldRunCase,
    sleepMs,
    writeAllFd,
} from "./batch83_helpers";

const INSERTED_HTML: []const u8 =
    "<!doctype html>\n" ++
    "<html>\n" ++
    "<head><meta charset=\"utf-8\" /><title>kitesurf inserted-script fixture</title></head>\n" ++
    "<body>\n" ++
    "<script>\n" ++
    "(function () {\n" ++
    "  var events = [];\n" ++
    "  function insert(src) {\n" ++
    "    var s = document.createElement(\"script\");\n" ++
    "    s.src = src;\n" ++
    "    s.onload = function () { events.push(\"load:\" + src); };\n" ++
    "    s.onerror = function () { events.push(\"error:\" + src); };\n" ++
    "    document.head.appendChild(s);\n" ++
    "  }\n" ++
    "  window.__insertedRan = false;\n" ++
    "  insert(\"/__fixtures/inserted-ok.js\");\n" ++
    "  insert(\"/__fixtures/inserted-missing.js\");\n" ++
    "  insert(\"/__fixtures/dropped-script.js\");\n" ++
    "  setTimeout(function () {\n" ++
    "    document.title = \"INSERTED:\" + JSON.stringify({\n" ++
    "      ran: window.__insertedRan,\n" ++
    "      events: events.sort(),\n" ++
    "    });\n" ++
    "  }, 6000);\n" ++
    "})();\n" ++
    "</script>\n" ++
    "</body>\n" ++
    "</html>";

struct ServerState {
    sfd: i32,
    stop: bool = false,
}

fn serveHttpWorker(st: *ServerState) {
    while (!st.stop) {
        const cfd = pollAccept(st.sfd, 50);
        if (cfd < 0) continue;

        let req_buf: [2048]u8 = undefined;
        const n = readFd(cfd, &req_buf);
        const req = req_buf[0..n];

        if (std.mem.indexOf(u8, req, "GET /__fixtures/inserted-script.html") != null) {
            let hdr: [256]u8 = undefined;
            const h = std.fmt.bufPrint(
                &hdr,
                "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n",
                .{INSERTED_HTML.len},
            ) catch "";
            writeAllFd(cfd, h);
            writeAllFd(cfd, INSERTED_HTML);
        } else if (std.mem.indexOf(u8, req, "GET /__fixtures/inserted-ok.js") != null) {
            const body = "window.__insertedRan = true;\n";
            let hdr: [256]u8 = undefined;
            const h = std.fmt.bufPrint(
                &hdr,
                "HTTP/1.1 200 OK\r\nContent-Type: application/javascript; charset=utf-8\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n",
                .{body.len},
            ) catch "";
            writeAllFd(cfd, h);
            writeAllFd(cfd, body);
        } else if (std.mem.indexOf(u8, req, "GET /__fixtures/dropped-script.js") != null) {
            // Drop connection mid-response without completing HTTP headers/body
            writeAllFd(cfd, "HTTP/1.1 200 OK\r\n");
        } else {
            const nf = "not found";
            let hdr: [256]u8 = undefined;
            const h = std.fmt.bufPrint(
                &hdr,
                "HTTP/1.1 404 Not Found\r\nContent-Type: text/plain\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n",
                .{nf.len},
            ) catch "";
            writeAllFd(cfd, h);
            writeAllFd(cfd, nf);
        }
        closeFd(cfd);
    }
}

pub fn runSuite(port: u16, http_port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    const case_name = "inserted external scripts: load, error, and silent transport failure";
    if (!shouldRunCase(case_filter, case_name)) {
        std.debug.print("[e2e_inserted_script] Summary: passed={d}, failed={d}\n", .{ passed, failed });
        return true;
    }

    const sfd = openLocalServerSocket(http_port);
    if (sfd < 0) {
        std.debug.print("[e2e_inserted_script] failed to bind http port {d}\n", .{http_port});
        checkCase("e2e_inserted_script", *passed, *failed, case_name, false);
        return false;
    }
    let srv_state = ServerState{ sfd: sfd, stop: false };
    const cfg = std.Thread.SpawnConfig{ stack_size: 4 * 1024 * 1024 };
    const srv_th = std.Thread.spawn(cfg, serveHttpWorker, .{&srv_state}) catch null;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        srv_state.stop = true;
        if (th := srv_th) th.join();
        closeFd(sfd);
        std.debug.print("[e2e_inserted_script] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    let url_buf: [128]u8 = undefined;
    const url = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/__fixtures/inserted-script.html", .{http_port}) catch "";

    let ok = false;
    if (url.len > 0 && client.gotoDomContentLoaded(url, 30000)) {
        const t0 = nowMs();
        let got_title = false;
        while ((nowMs() - t0) < 30000) {
            if (client.evalTrue("document.title.startsWith('INSERTED:')")) {
                got_title = true;
                break;
            }
            sleepMs(100);
        }
        if (got_title) {
            const title_res = client.evaluate("document.title") catch "";
            defer if (title_res.len > 0) alloc.free(title_res);
            std.debug.print("[e2e_inserted_script] title_res={s}\n", .{title_res});
            ok = client.evalTrue(
                "(() => {" ++
                "  const t = document.title;" ++
                "  if (!t.startsWith('INSERTED:')) return false;" ++
                "  const o = JSON.parse(t.slice(9));" ++
                "  return o.ran === true && JSON.stringify(o.events) === JSON.stringify(['error:/__fixtures/inserted-missing.js','load:/__fixtures/inserted-ok.js']);" ++
                "})()",
            );
        } else {
            const title_res = client.evaluate("document.title") catch "";
            defer if (title_res.len > 0) alloc.free(title_res);
            std.debug.print("[e2e_inserted_script] timeout title_res={s}\n", .{title_res});
        }
    }

    srv_state.stop = true;
    if (th := srv_th) th.join();
    closeFd(sfd);

    checkCase("e2e_inserted_script", *passed, *failed, case_name, ok);
    std.debug.print("[e2e_inserted_script] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
