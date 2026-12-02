// Lightweight POSIX HTTP/1.1 test server for batch10 Playwright CP suites.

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
        "HTTP/1.1 200 OK\r\nContent-Type: {s}\r\nContent-Length: {d}\r\nAccess-Control-Allow-Origin: *\r\nConnection: close\r\n\r\n{s}",
        .{ content_type, body.len, body },
    ) catch return;
    writeAllFd(fd, resp);
}

fn sendResponseWithHeader(fd: i32, content_type: []const u8, extra_header: []const u8, body: []const u8) {
    let resp_buf: [8192]u8 = undefined;
    const resp = std.fmt.bufPrint(
        &resp_buf,
        "HTTP/1.1 200 OK\r\nContent-Type: {s}\r\n{s}\r\nContent-Length: {d}\r\nAccess-Control-Allow-Origin: *\r\nConnection: close\r\n\r\n{s}",
        .{ content_type, extra_header, body.len, body },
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
    last_method_buf: [32]u8 = undefined,
    last_method_len: usize = 0,
    last_path_buf: [256]u8 = undefined,
    last_path_len: usize = 0,
    last_headers_buf: [2048]u8 = undefined,
    last_headers_len: usize = 0,
    last_body_buf: [2048]u8 = undefined,
    last_body_len: usize = 0,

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

    pub fn resetLast(*_) {
        _.lock();
        defer _.unlock();
        _.last_method_len = 0;
        _.last_path_len = 0;
        _.last_headers_len = 0;
        _.last_body_len = 0;
    }

    pub fn copyLastMethod(*_, out: []u8): []const u8 {
        _.lock();
        defer _.unlock();
        const n = @min(out.len, _.last_method_len);
        @memcpy(out[0..n], _.last_method_buf[0..n]);
        return out[0..n];
    }

    pub fn copyLastPath(*_, out: []u8): []const u8 {
        _.lock();
        defer _.unlock();
        const n = @min(out.len, _.last_path_len);
        @memcpy(out[0..n], _.last_path_buf[0..n]);
        return out[0..n];
    }

    pub fn copyLastBody(*_, out: []u8): []const u8 {
        _.lock();
        defer _.unlock();
        const n = @min(out.len, _.last_body_len);
        @memcpy(out[0..n], _.last_body_buf[0..n]);
        return out[0..n];
    }

    pub fn copyLastHeader(*_, name: []const u8, out: []u8): ([]const u8)? {
        _.lock();
        defer _.unlock();
        const hdrs = _.last_headers_buf[0.._.last_headers_len];
        let it = std.mem.splitSequence(u8, hdrs, "\r\n");
        while (line := it.next()) {
            if (colon := std.mem.indexOfScalar(u8, line, ':')) {
                const k = std.mem.trim(u8, line[0..colon], " \t");
                if (std.ascii.eqlIgnoreCase(k, name)) {
                    const v = std.mem.trim(u8, line[colon + 1 ..], " \t");
                    const n = @min(out.len, v.len);
                    @memcpy(out[0..n], v[0..n]);
                    return out[0..n];
                }
            }
        }
        return null;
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

fn parseContentLength(hdrs: []const u8): usize {
    let it = std.mem.splitScalar(u8, hdrs, '\n');
    while (raw_line := it.next()) {
        const line = std.mem.trim(u8, raw_line, " \t\r");
        if (line.len >= 15 && std.ascii.eqlIgnoreCase(line[0..15], "content-length:")) {
            const val = std.mem.trim(u8, line[15..], " \t");
            return std.fmt.parseInt(usize, val, 10) catch 0;
        }
    }
    return 0;
}

fn handleConn(srv: *MiniHttpServer, fd: i32) {
    let req_buf: [8192]u8 = undefined;
    let total: usize = 0;
    let hdr_end_opt: usize? = null;
    let expected_total: usize = 0;
    while (total < req_buf.len) {
        const n_isize = unsafe { recv(fd, req_buf[total..].ptr, req_buf.len - total, 0) };
        if (n_isize <= 0) break;
        total += @as(usize, @intCast(n_isize));
        if (hdr_end_opt == null) {
            if (he := std.mem.indexOf(u8, req_buf[0..total], "\r\n\r\n")) {
                hdr_end_opt = he;
                const first_crlf = std.mem.indexOf(u8, req_buf[0..he], "\r\n") ?? he;
                const hdr_start = if (first_crlf + 2 <= he) first_crlf + 2 else he;
                const cl = parseContentLength(req_buf[hdr_start..he]);
                expected_total = he + 4 + cl;
            }
        }
        if (hdr_end_opt != null && total >= expected_total) break;
    }
    if (total == 0) return;
    const raw = req_buf[0..total];

    const first_crlf = std.mem.indexOf(u8, raw, "\r\n") ?? raw.len;
    const req_line = raw[0..first_crlf];
    let method: []const u8 = "GET";
    let path: []const u8 = "/";
    if (sp1 := std.mem.indexOfScalar(u8, req_line, ' ')) {
        method = req_line[0..sp1];
        const rest = req_line[sp1 + 1 ..];
        if (sp2 := std.mem.indexOfScalar(u8, rest, ' ')) {
            path = rest[0..sp2];
        } else {
            path = rest;
        }
    }

    const hdr_end = std.mem.indexOf(u8, raw, "\r\n\r\n") ?? raw.len;
    const hdr_start = if (first_crlf + 2 <= hdr_end) first_crlf + 2 else hdr_end;
    const hdrs = raw[hdr_start..hdr_end];
    const body = if (hdr_end + 4 <= raw.len) raw[hdr_end + 4 ..] else "";

    if (!std.mem.eql(u8, path, "/favicon.ico")) {
        srv.lock();
        srv.req_count += 1;
        const mn = @min(srv.last_method_buf.len, method.len);
        @memcpy(srv.last_method_buf[0..mn], method[0..mn]);
        srv.last_method_len = mn;
        const pn = @min(srv.last_path_buf.len, path.len);
        @memcpy(srv.last_path_buf[0..pn], path[0..pn]);
        srv.last_path_len = pn;
        const hn = @min(srv.last_headers_buf.len, hdrs.len);
        @memcpy(srv.last_headers_buf[0..hn], hdrs[0..hn]);
        srv.last_headers_len = hn;
        const bn = @min(srv.last_body_buf.len, body.len);
        @memcpy(srv.last_body_buf[0..bn], body[0..bn]);
        srv.last_body_len = bn;
        srv.unlock();
    }

    if (std.mem.eql(u8, path, "/one-style.css")) {
        sendResponse(fd, "text/css; charset=utf-8", "body { background: #fff; }");
        return;
    }

    if (std.mem.eql(u8, path, "/one-style.html")) {
        sendHtml(fd, "<!doctype html><html><head><link rel='stylesheet' href='./one-style.css'></head><body><div>one style</div></body></html>");
        return;
    }

    if (std.mem.eql(u8, path, "/title.html")) {
        sendHtml(fd, "<!doctype html><html><head><title>Woof-Woof</title></head><body><div>title</div></body></html>");
        return;
    }

    if (std.mem.eql(u8, path, "/global-var.html")) {
        sendHtml(fd, "<!doctype html><html><head><script>window.globalVar = 123;</script></head><body>globalVar</body></html>");
        return;
    }

    if (std.mem.eql(u8, path, "/data.json")) {
        sendResponse(fd, "application/json", "{\"ok\":true,\"value\":42}");
        return;
    }

    if (std.mem.eql(u8, path, "/sleep.zzz")) {
        sendResponse(fd, "text/plain", "slept");
        return;
    }

    if (std.mem.eql(u8, path, "/something")) {
        sendResponse(fd, "text/plain", "done");
        return;
    }

    if (std.mem.eql(u8, path, "/sample")) {
        sendResponseWithHeader(fd, "text/plain", "foo: bar", "Woo-hoo");
        return;
    }

    if (std.mem.eql(u8, path, "/redirect.html")) {
        sendRedirect(fd, "/empty.html");
        return;
    }

    if (std.mem.startsWith(u8, path, "/empty.html")) {
        sendHtml(fd, "<!doctype html><html><head><title>empty</title></head><body></body></html>");
        return;
    }

    sendHtml(fd, "<!doctype html><html><head><title>page</title></head><body>ok</body></html>");
}
