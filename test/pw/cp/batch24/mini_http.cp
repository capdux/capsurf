// Lightweight POSIX HTTP/1.1 test server for batch24 Playwright CP suites.

@c {
    struct SockAddrIn {
        sin_family: u16,
        sin_port: u16,
        sin_addr: u32,
        sin_zero: [8]u8,
    }
    fn socket(domain: i32, stype: i32, proto: i32): i32;
    fn setsockopt(sockfd: i32, level: i32, optname: i32, optval: *const i32, optlen: u32): i32;
    fn bind(sockfd: i32, addr: *const SockAddrIn, addrlen: u32): i32;
    fn listen(sockfd: i32, backlog: i32): i32;
    fn accept(sockfd: i32, addr: *!?, addrlen: *!?): i32;
    fn connect(sockfd: i32, addr: *const SockAddrIn, addrlen: u32): i32;
    fn recv(sockfd: i32, buf: [*]u8!, len: usize, flags: i32): isize;
    fn send(sockfd: i32, buf: [*]const u8!, len: usize, flags: i32): isize;
    fn close(fd: i32): i32;
    fn usleep(usec: u32): i32;
}

fn htons(v: u16): u16 {
    return (v >> 8) | ((v & 0xff) << 8);
}

fn writeAllFd(fd: i32, data: []const u8) {
    let off: usize = 0;
    while (off < data.len) {
        const sent = unsafe { send(fd, data[off..].ptr, data.len - off, 0) };
        if (sent <= 0) break;
        off += @as(usize, @intCast(sent));
    }
}

fn sendResponse(fd: i32, status: []const u8, content_type: []const u8, body: []const u8) {
    let resp_buf: [8192]u8 = undefined;
    const resp = std.fmt.bufPrint(
        &resp_buf,
        "HTTP/1.1 {s}\r\nContent-Type: {s}\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n{s}",
        .{ status, content_type, body.len, body },
    ) catch return;
    writeAllFd(fd, resp);
}

fn sendRedirect(fd: i32, location: []const u8) {
    let resp_buf: [1024]u8 = undefined;
    const resp = std.fmt.bufPrint(
        &resp_buf,
        "HTTP/1.1 302 Found\r\nLocation: {s}\r\nContent-Length: 0\r\nConnection: close\r\n\r\n",
        .{location},
    ) catch return;
    writeAllFd(fd, resp);
}

pub struct MiniHttpServer {
    port: u16,
    listen_fd: i32 = -1,
    running: bool = false,
    thread: std.Thread? = null,
    lock_flag: std.atomic.Value(bool) = std.atomic.Value(bool).init(false),
    req_count: u32 = 0,

    static fn init(port: u16): MiniHttpServer {
        return MiniHttpServer{
            port: port,
        };
    }

    fn start(*_): bool {
        const fd = socket(2, 1, 0);
        if (fd < 0) return false;
        const one: i32 = 1;
        * = unsafe { setsockopt(fd, 1, 2, &one, 4) };
        const addr = SockAddrIn{
            sin_family: 2,
            sin_port: htons(_.port),
            sin_addr: 0x0100007f,
            sin_zero: [ 0, 0, 0, 0, 0, 0, 0, 0 ],
        };
        if (unsafe { bind(fd, &addr, @sizeOf(SockAddrIn)) } < 0) {
            * = close(fd);
            return false;
        }
        if (listen(fd, 16) < 0) {
            * = close(fd);
            return false;
        }
        _.listen_fd = fd;
        _.running = true;
        const th = std.Thread.spawn(.{}, serverLoop, .{_}) catch {
            _.running = false;
            * = close(fd);
            _.listen_fd = -1;
            return false;
        };
        _.thread = th;
        * = usleep(20_000);
        return true;
    }

    fn stop(*_) {
        _.running = false;
        const cfd = socket(2, 1, 0);
        if (cfd >= 0) {
            const addr = SockAddrIn{
                sin_family: 2,
                sin_port: htons(_.port),
                sin_addr: 0x0100007f,
                sin_zero: [ 0, 0, 0, 0, 0, 0, 0, 0 ],
            };
            * = unsafe { connect(cfd, &addr, @sizeOf(SockAddrIn)) };
            * = close(cfd);
        }
        if (th := _.thread) {
            th.join();
            _.thread = null;
        }
        if (_.listen_fd >= 0) {
            * = close(_.listen_fd);
            _.listen_fd = -1;
        }
    }

    fn lock(*_) {
        while (_.lock_flag.swap(true, .acquire)) {
            std.atomic.spinLoopHint();
        }
    }

    fn unlock(*_) {
        _.lock_flag.store(false, .release);
    }

    fn getReqCount(*_): u32 {
        _.lock();
        defer _.unlock();
        return _.req_count;
    }

    static fn serverLoop(srv: *MiniHttpServer) {
        while (srv.running) {
            const cfd = accept(srv.listen_fd, null, null);
            if (cfd < 0) {
                if (!srv.running) break;
                continue;
            }
            if (!srv.running) {
                * = close(cfd);
                break;
            }
            srv.handleClient(cfd);
            * = close(cfd);
        }
    }

    fn handleClient(*_, cfd: i32) {
        let buf: [4096]u8 = undefined;
        const n = unsafe { recv(cfd, &buf, buf.len, 0) };
        if (n <= 0) return;
        const req = buf[0..@as(usize, @intCast(n))];

        const line_end = std.mem.indexOf(u8, req, "\r\n") ?? req.len;
        const first_line = req[0..line_end];
        let parts = std.mem.splitScalar(u8, first_line, ' ');
        * = parts.next();
        const raw_path = parts.next() ?? "/";
        const q_pos = std.mem.indexOfScalar(u8, raw_path, '?') ?? raw_path.len;
        const path = raw_path[0..q_pos];

        _.lock();
        _.req_count += 1;
        _.unlock();

        if (std.mem.eql(u8, path, "/empty.html")) {
            sendResponse(cfd, "200 OK", "text/html", "<!doctype html><html><head><title>Empty</title></head><body></body></html>");
            return;
        }
        if (std.mem.eql(u8, path, "/grid.html")) {
            sendResponse(cfd, "200 OK", "text/html", "<!doctype html><html><body><div class=\"box\"></div><div class=\"box\"></div></body></html>");
            return;
        }
        if (std.mem.eql(u8, path, "/rrredirect")) {
            sendRedirect(cfd, "/frames/one-frame.html");
            return;
        }
        if (std.mem.eql(u8, path, "/frames/one-frame.html")) {
            sendResponse(cfd, "200 OK", "text/html", "<!doctype html><html><body><iframe src=\"/frames/frame.html\"></iframe></body></html>");
            return;
        }
        if (std.mem.eql(u8, path, "/frames/frame.html")) {
            sendResponse(cfd, "200 OK", "text/html", "<!doctype html><html><head><link rel=\"stylesheet\" href=\"/frames/style.css\"><script src=\"/frames/script.js\"></script></head><body><div>frame</div></body></html>");
            return;
        }
        if (std.mem.eql(u8, path, "/frames/script.js")) {
            sendResponse(cfd, "200 OK", "application/javascript", "globalThis.__frame_script = 1;");
            return;
        }
        if (std.mem.eql(u8, path, "/frames/style.css")) {
            sendResponse(cfd, "200 OK", "text/css", "body { margin: 0; }");
            return;
        }
        if (std.mem.eql(u8, path, "/page.html")) {
            sendResponse(cfd, "200 OK", "text/html", "<!doctype html><html><body>original</body></html>");
            return;
        }
        if (std.mem.eql(u8, path, "/data_for_worker")) {
            sendResponse(cfd, "200 OK", "text/plain", "failed to intercept");
            return;
        }
        if (std.mem.eql(u8, path, "/worker/worker.html")) {
            sendResponse(cfd, "200 OK", "text/html", "<!doctype html><html><body><script>new Worker('/worker/worker.js');</script></body></html>");
            return;
        }
        if (std.mem.eql(u8, path, "/worker/worker.js")) {
            sendResponse(cfd, "200 OK", "application/javascript", "console.log('original');");
            return;
        }
        if (std.mem.eql(u8, path, "/worker/worker-http-import.html")) {
            sendResponse(cfd, "200 OK", "text/html", "<!doctype html><html><body><div id=\"status\"></div><script>const w = new Worker('/worker/worker-import.js'); w.onmessage = () => { document.getElementById('status').textContent = 'finished'; };</script></body></html>");
            return;
        }
        if (std.mem.eql(u8, path, "/worker/worker-import.js")) {
            sendResponse(cfd, "200 OK", "application/javascript", "importScripts('/frames/script.js'); postMessage('done');");
            return;
        }
        if (std.mem.eql(u8, path, "/intercept-me")) {
            sendResponse(cfd, "200 OK", "text/plain", "not intercepted");
            return;
        }

        sendResponse(cfd, "200 OK", "text/html", "<!doctype html><html><body>ok</body></html>");
    }
}
