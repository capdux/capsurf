// Lightweight POSIX HTTP/1.1 test server for batch9 Playwright CP suites.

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

fn sendResponse(fd: i32, content_type: []const u8, body: []const u8) {
    let resp_buf: [8192]u8 = undefined;
    const resp = std.fmt.bufPrint(
        &resp_buf,
        "HTTP/1.1 200 OK\r\nContent-Type: {s}\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n{s}",
        .{ content_type, body.len, body },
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

fn sendHtml(fd: i32, body: []const u8) {
    sendResponse(fd, "text/html; charset=utf-8", body);
}

pub struct MiniHttpServer {
    port: u16,
    listen_fd: i32 = -1,
    running: bool = false,
    thread: std.Thread? = null,
    lock_flag: std.atomic.Value(bool) = std.atomic.Value(bool).init(false),
    req_count: u32 = 0,
    tracker_count: u32 = 0,

    pub static fn init(port: u16): MiniHttpServer {
        return MiniHttpServer{
            port: port,
        };
    }

    pub fn start(*_): bool {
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

    pub fn stop(*_) {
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

    pub fn getReqCount(*_): u32 {
        _.lock();
        defer _.unlock();
        return _.req_count;
    }

    fn lock(*_) {
        while (_.lock_flag.swap(true, .acquire)) {
            std.atomic.spinLoopHint();
        }
    }

    fn unlock(*_) {
        _.lock_flag.store(false, .release);
    }
}

fn serverLoop(srv: *MiniHttpServer) {
    while (srv.running) {
        const cfd = accept(srv.listen_fd, null, null);
        if (cfd < 0) break;
        if (!srv.running) {
            * = close(cfd);
            break;
        }
        handleConn(srv, cfd);
        * = close(cfd);
    }
}

fn handleConn(srv: *MiniHttpServer, fd: i32) {
    let req_buf: [4096]u8 = undefined;
    const n_isize = unsafe { recv(fd, &req_buf, req_buf.len, 0) };
    if (n_isize <= 0) return;
    const n: usize = @intCast(n_isize);
    const raw = req_buf[0..n];

    const first_crlf = std.mem.indexOf(u8, raw, "\r\n") ?? raw.len;
    const req_line = raw[0..first_crlf];
    let path: []const u8 = "/";
    if (sp1 := std.mem.indexOfScalar(u8, req_line, ' ')) {
        const rest = req_line[sp1 + 1 ..];
        if (sp2 := std.mem.indexOfScalar(u8, rest, ' ')) {
            path = rest[0..sp2];
        } else {
            path = rest;
        }
    }

    if (!std.mem.eql(u8, path, "/favicon.ico")) {
        srv.lock();
        defer srv.unlock();
        srv.req_count += 1;
    }

    if (std.mem.eql(u8, path, "/one-style.css")) {
        sendResponse(fd, "text/css; charset=utf-8", "body { background: #fff; }");
        return;
    }

    if (std.mem.eql(u8, path, "/one-style.html")) {
        sendHtml(fd, "<!doctype html><html><head><link rel='stylesheet' href='./one-style.css'></head><body><div>one style</div></body></html>");
        return;
    }

    if (std.mem.eql(u8, path, "/fail-style.css")) {
        // Close immediately without sending response to simulate connection reset / empty response.
        return;
    }

    if (std.mem.eql(u8, path, "/fail-style.html")) {
        sendHtml(fd, "<!doctype html><html><head><link rel='stylesheet' href='./fail-style.css'></head><body><div>fail style</div></body></html>");
        return;
    }

    if (std.mem.eql(u8, path, "/redirect.html")) {
        sendRedirect(fd, "/empty.html");
        return;
    }

    if (std.mem.eql(u8, path, "/tracker")) {
        srv.lock();
        srv.tracker_count += 1;
        const cnt = srv.tracker_count;
        srv.unlock();
        let body_buf: [128]u8 = undefined;
        const body = std.fmt.bufPrint(&body_buf, "request count: {d}", .{cnt}) catch "request count: 1";
        sendHtml(fd, body);
        return;
    }

    if (std.mem.eql(u8, path, "/home")) {
        sendHtml(
            fd,
            "<!doctype html><html><head></head><body>" ++
            "<script>window.eventLog = []; window.addEventListener('load', () => { window.eventLog.push('load'); });</script>" ++
            "<form id='trackerForm' action='/tracker' method='post' target='tracker'><input type='submit'></form>" ++
            "<iframe name='tracker' src='/tracker'></iframe>" ++
            "</body></html>",
        );
        return;
    }

    if (std.mem.eql(u8, path, "/error.html")) {
        sendHtml(
            fd,
            "<!doctype html><html><head><title>error</title></head><body>" ++
            "<script>\nfunction a() { b(); }\nfunction b() { c(); }\nfunction c() { throw new Error('Fancy error!'); }\na();\n//# sourceURL=myscript.js\n</script>" ++
            "</body></html>",
        );
        return;
    }

    if (std.mem.eql(u8, path, "/illegal-char.html")) {
        sendHtml(
            fd,
            "<!doctype html><html><head><meta charset='UTF-8'><title>illegal</title></head><body>" ++
            "<script>let a=10\xef\xbc\x9b</script>" ++
            "</body></html>",
        );
        return;
    }

    if (std.mem.eql(u8, path, "/busted-array.html")) {
        sendHtml(
            fd,
            "<!doctype html><html><head><title>busted</title></head><body>" ++
            "<script>Array.prototype.map = null; Array.prototype.push = null;</script>" ++
            "</body></html>",
        );
        return;
    }

    if (std.mem.startsWith(u8, path, "/frame.html") || std.mem.startsWith(u8, path, "/frames/frame.html")) {
        sendHtml(fd, "<!doctype html><html><head><title>frame</title></head><body><div>A frame</div></body></html>");
        return;
    }

    if (std.mem.eql(u8, path, "/frames/nested-frames.html")) {
        sendHtml(fd, "<!doctype html><html><body><iframe name=\"nested\" src=\"/frames/frame.html\"></iframe></body></html>");
        return;
    }

    if (std.mem.startsWith(u8, path, "/empty.html")) {
        sendHtml(fd, "<!doctype html><html><head><title>empty</title></head><body></body></html>");
        return;
    }

    sendHtml(fd, "<!doctype html><html><head><title>page</title></head><body>ok</body></html>");
}
