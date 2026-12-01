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
} from "./batch71_helpers";

struct LandingServerCtx {
    listen_fd: i32,
    stop: bool,
}

fn landingServerThread(ctx: *LandingServerCtx) {
    let req_buf: [4096]u8 = undefined;
    const body = "<!doctype html><title>Landing</title><p>The real page.</p><button onclick=\"document.title = 'DONE continued'\">Continue</button>";
    const resp =
        "HTTP/1.1 200 OK\r\n" ++
        "Content-Type: text/html; charset=utf-8\r\n" ++
        "Connection: close\r\n" ++
        "\r\n" ++
        body;
    while (!ctx.stop) {
        const cfd = pollAccept(ctx.listen_fd, 50);
        if (cfd < 0) continue;
        * = readFd(cfd, &req_buf);
        writeAllFd(cfd, resp);
        closeFd(cfd);
    }
}

fn waitForUrl(client: *CdpClient, want: []const u8, timeout_ms: i64): bool {
    const t0 = nowMs();
    while ((nowMs() - t0) < timeout_ms) {
        if (res := (client.evaluate("location.href") catch null)) {
            defer client.alloc.free(res);
            if (std.mem.indexOf(u8, res, want) != null) {
                return true;
            }
        }
        sleepMs(200);
    }
    return false;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_button_descendant_submit] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const sfd = openLocalServerSocket(20698);
    if (sfd < 0) {
        std.debug.print("[e2e_button_descendant_submit] failed to bind http port 20698\n", .{});
        return false;
    }
    defer closeFd(sfd);

    let srv_ctx = LandingServerCtx{ listen_fd: sfd, stop: false };
    const srv_cfg = std.Thread.SpawnConfig{ stack_size: 4 * 1024 * 1024 };
    const srv_th = std.Thread.spawn(srv_cfg, landingServerThread, .{ &srv_ctx }) catch null;
    defer {
        srv_ctx.stop = true;
        if (th := srv_th) th.join();
    }

    if (shouldRunCase(case_filter, "a click on a submit button's inner span submits the form (get)")) {
        const html =
            "<!doctype html><title>Form</title>" ++
            "<form action=\"http://127.0.0.1:20698/__fixtures/navigation-landing.html\" method=\"get\">" ++
            "<input type=\"hidden\" name=\"q\" value=\"x\">" ++
            "<button><span id=\"label\" style=\"padding:20px;display:inline-block\">Accept all</span></button>" ++
            "</form>";
        const nav_ok = client.gotoDataHtml(html, 15000);
        const click_ok = nav_ok && client.clickSelector("#label");
        const ok = click_ok && waitForUrl(
            *client,
            "\"value\":\"http://127.0.0.1:20698/__fixtures/navigation-landing.html?q=x\"",
            15000,
        );
        checkCase(
            "e2e_button_descendant_submit",
            *passed,
            *failed,
            "a click on a submit button's inner span submits the form (get)",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a click on a submit button's inner span submits the form (post)")) {
        const html =
            "<!doctype html><title>Form</title>" ++
            "<form action=\"http://127.0.0.1:20698/__fixtures/navigation-landing.html\" method=\"post\">" ++
            "<input type=\"hidden\" name=\"q\" value=\"x\">" ++
            "<button><span id=\"label\" style=\"padding:20px;display:inline-block\">Accept all</span></button>" ++
            "</form>";
        const nav_ok = client.gotoDataHtml(html, 15000);
        const click_ok = nav_ok && client.clickSelector("#label");
        const ok = click_ok && waitForUrl(
            *client,
            "\"value\":\"http://127.0.0.1:20698/__fixtures/navigation-landing.html\"",
            15000,
        );
        checkCase(
            "e2e_button_descendant_submit",
            *passed,
            *failed,
            "a click on a submit button's inner span submits the form (post)",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a span inside a button that prevents default does not submit")) {
        const html =
            "<!doctype html><title>Form</title>" ++
            "<form action=\"http://127.0.0.1:20698/__fixtures/navigation-landing.html\" onsubmit=\"window.submitted = true\">" ++
            "<button onclick=\"event.preventDefault(); document.title='HANDLED'\">" ++
            "<span id=\"label\" style=\"padding:20px;display:inline-block\">Go</span></button></form>";
        const nav_ok = client.gotoDataHtml(html, 15000);
        const click_ok = nav_ok && client.clickSelector("#label");
        const ok = click_ok && client.evalTrue(
            "JSON.stringify([document.title, window.submitted === true, location.protocol]) === JSON.stringify(['HANDLED', false, 'data:'])",
        );
        checkCase(
            "e2e_button_descendant_submit",
            *passed,
            *failed,
            "a span inside a button that prevents default does not submit",
            ok,
        );
    }

    std.debug.print("[e2e_button_descendant_submit] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
