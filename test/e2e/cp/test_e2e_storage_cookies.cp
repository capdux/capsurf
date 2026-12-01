import { chromium, Browser, BrowserContext, BrowserContextOptions, Page, LaunchOptions, GotoOptions, CDPSession } from "playwright";
import { evalTrue, evalContains, checkCase } from "./e2e_helpers";

@c {
    struct SockAddrIn {
        sin_family: u16,
        sin_port: u16,
        sin_addr: u32,
        sin_zero: [8]u8,
    }
    fn socket(domain: i32, stype: i32, protocol: i32): i32;
    fn setsockopt(fd: i32, level: i32, optname: i32, optval: *const i32, optlen: u32): i32;
    fn bind(fd: i32, addr: *const SockAddrIn, addrlen: u32): i32;
    fn listen(fd: i32, backlog: i32): i32;
    fn accept(fd: i32, addr: *!?, addrlen: *!?): i32;
    fn read(fd: i32, buf: [*]u8!, count: usize): isize;
    fn write(fd: i32, buf: [*]const u8!, count: usize): isize;
    fn shutdown(fd: i32, how: i32): i32;
    fn close(fd: i32): i32;
    struct PollFd {
        fd: i32,
        events: i16,
        revents: i16,
    }
    fn poll(fds: *PollFd, nfds: usize, timeout: i32): i32;
}

fn htons(v: u16): u16 {
    return ((v & 0xFF) << 8) | ((v >> 8) & 0xFF);
}

struct CookieServerCtx {
    listen_fd: i32,
    stop: bool = false,
}

fn cookieServerThread(ctx: *CookieServerCtx) {
    const resp =
        "HTTP/1.1 200 OK\r\n" ++
        "Content-Type: text/html; charset=utf-8\r\n" ++
        "Set-Cookie: server_cookie=hello; Path=/\r\n" ++
        "Connection: close\r\n" ++
        "Content-Length: 43\r\n\r\n" ++
        "<!doctype html><html><body>ok</body></html>";
    let req_buf: [1024]u8 = undefined;
    let count: u32 = 0;
    while (!ctx.stop && count < 16) {
        let pfd = PollFd{ fd: ctx.listen_fd, events: 1, revents: 0 };
        const pr = unsafe { poll(&pfd, 1, 50) };
        if (pr <= 0) continue;
        const client_fd = accept(ctx.listen_fd, null, null);
        if (client_fd < 0) break;
        count += 1;
        unsafe {
            * = read(client_fd, &req_buf, req_buf.len);
            * = write(client_fd, resp.ptr, resp.len);
        }
        * = close(client_fd);
    }
}

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    // Start local HTTP server on 127.0.0.1:(port + 100)
    const http_port: u16 = port + 100;
    const sfd = socket(2, 1, 0); // AF_INET=2, SOCK_STREAM=1
    if (sfd < 0) {
        std.debug.print("[e2e_storage_cookies] socket error\n", .{});
        return false;
    }
    const one: i32 = 1;
    * = setsockopt(sfd, 1, 2, &one, 4); // SOL_SOCKET=1, SO_REUSEADDR=2
    let addr = SockAddrIn{
        sin_family: 2,
        sin_port: htons(http_port),
        sin_addr: 0x0100007F, // 127.0.0.1 in network byte order (little-endian)
        sin_zero: [ 0, 0, 0, 0, 0, 0, 0, 0 ],
    };
    if (bind(sfd, &addr, @sizeOf(SockAddrIn)) < 0 || listen(sfd, 8) < 0) {
        std.debug.print("[e2e_storage_cookies] bind/listen error on port {d}\n", .{http_port});
        * = close(sfd);
        return false;
    }

    let srv_ctx = CookieServerCtx{ listen_fd: sfd, stop: false };
    const srv_th: std.Thread = std.Thread.spawn(.{}, cookieServerThread, .{&srv_ctx}) catch {
        * = close(sfd);
        return false;
    };

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        srv_ctx.stop = true;
        * = close(sfd);
        srv_th.join();
        std.debug.print("[e2e_storage_cookies] launch error: {any}\n", .{e});
        return false;
    };
    defer {
        browser.close();
        browser.deinit();
        srv_ctx.stop = true;
        * = shutdown(sfd, 2);
        * = close(sfd);
        srv_th.join();
    }

    const ctx: *BrowserContext = browser.newContext(BrowserContextOptions{}) catch return false;
    const page: *Page = ctx.newPage() catch return false;
    let cdp: CDPSession = ctx.newCDPSession(page) catch return false;

    let url_buf: [128]u8 = undefined;
    const url = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/cookies.html", .{http_port}) catch return false;

    // Case 1: Set-Cookie from HTTP response visible via Storage.getCookies
    let ok1: bool = false;
    let g1 = true;
    * = page.goto(url, GotoOptions{}) catch {
        g1 = false;
    };
    if (g1) {
        const res = cdp.send("Storage.getCookies", "{}") catch "";
        ok1 = std.mem.indexOf(u8, res, "server_cookie") != null && std.mem.indexOf(u8, res, "hello") != null;
    }
    checkCase("e2e_storage_cookies", *passed, *failed, "storage-getCookies-sees-server-cookie", ok1);

    // Case 2: Storage.setCookies + next-nav document.cookie visibility
    let ok2: bool = false;
    const set_params = "{\"cookies\":[{\"name\":\"ks_e2e\",\"value\":\"wave3\",\"domain\":\"127.0.0.1\",\"path\":\"/\"}]}";
    let s2 = true;
    * = cdp.send("Storage.setCookies", set_params) catch {
        s2 = false;
    };
    if (s2) {
        const res2 = cdp.send("Storage.getCookies", "{}") catch "";
        if (std.mem.indexOf(u8, res2, "ks_e2e") != null && std.mem.indexOf(u8, res2, "wave3") != null) {
            let g2 = true;
            * = page.goto(url, GotoOptions{}) catch {
                g2 = false;
            };
            if (g2) {
                ok2 = evalContains(page, "document.cookie", "ks_e2e=wave3");
            }
        }
    }
    checkCase("e2e_storage_cookies", *passed, *failed, "storage-setCookies-visible-in-document-cookie", ok2);

    // Case 3: Storage.clearCookies empties cookie jar
    let ok3: bool = false;
    let s3 = true;
    * = cdp.send("Storage.clearCookies", "{}") catch {
        s3 = false;
    };
    if (s3) {
        const res3 = cdp.send("Storage.getCookies", "{}") catch "";
        ok3 = std.mem.indexOf(u8, res3, "\"cookies\":[]") != null;
    }
    checkCase("e2e_storage_cookies", *passed, *failed, "storage-clearCookies-empties-jar", ok3);

    // Case 4: localStorage round-trip on HTTP origin
    const ok4 = evalTrue(page, "(() => { localStorage.setItem('e2e_k', 'e2e_v'); return localStorage.getItem('e2e_k') === 'e2e_v'; })()");
    checkCase("e2e_storage_cookies", *passed, *failed, "localStorage-round-trip", ok4);

    std.debug.print("[e2e_storage_cookies] SUMMARY: {d}/{d} passed\n", .{ passed, passed + failed });
    return failed == 0;
}
