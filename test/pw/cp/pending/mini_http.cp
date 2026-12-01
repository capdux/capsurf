// Lightweight POSIX HTTP/1.1 test server for pending Playwright CP suites.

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

pub struct MiniHttpServer {
    port: u16,
    listen_fd: i32 = -1,
    running: bool = false,
    thread: std.Thread? = null,
    lock_flag: std.atomic.Value(bool) = std.atomic.Value(bool).init(false),
    last_path_buf: [256]u8 = undefined,
    last_path_len: usize = 0,
    last_headers_buf: [4096]u8 = undefined,
    last_headers_len: usize = 0,
    req_count: u32 = 0,

    pub static fn init(port: u16): MiniHttpServer {
        return MiniHttpServer{
            port: port,
        };
    }

    pub fn start(*_): bool {
        const fd = socket(2, 1, 0); // AF_INET=2, SOCK_STREAM=1
        if (fd < 0) return false;
        const one: i32 = 1;
        * = unsafe { setsockopt(fd, 1, 2, &one, 4) }; // SOL_SOCKET=1, SO_REUSEADDR=2
        const addr = SockAddrIn{
            sin_family: 2,
            sin_port: htons(_.port),
            sin_addr: 0x0100007f, // 127.0.0.1 in little-endian network byte order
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
        // Wake up accept()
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

    pub fn resetCapture(*_) {
        _.lock();
        defer _.unlock();
        _.last_path_len = 0;
        _.last_headers_len = 0;
    }

    pub fn hasHeader(*_, key_lower: []const u8, expected_val: []const u8): bool {
        _.lock();
        defer _.unlock();
        const hdrs = _.last_headers_buf[0.._.last_headers_len];
        let it = std.mem.splitSequence(u8, hdrs, "\r\n");
        while (line := it.next()) {
            const colon = std.mem.indexOfScalar(u8, line, ':') ?? continue;
            const k = std.mem.trim(u8, line[0..colon], " \t");
            const v = std.mem.trim(u8, line[colon + 1 ..], " \t");
            if (std.ascii.eqlIgnoreCase(k, key_lower) && std.mem.eql(u8, v, expected_val)) {
                return true;
            }
        }
        return false;
    }

    pub fn countHeader(*_, key_lower: []const u8): u32 {
        _.lock();
        defer _.unlock();
        const hdrs = _.last_headers_buf[0.._.last_headers_len];
        let count: u32 = 0;
        let it = std.mem.splitSequence(u8, hdrs, "\r\n");
        while (line := it.next()) {
            const colon = std.mem.indexOfScalar(u8, line, ':') ?? continue;
            const k = std.mem.trim(u8, line[0..colon], " \t");
            if (std.ascii.eqlIgnoreCase(k, key_lower)) {
                count += 1;
            }
        }
        return count;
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
        const plen = @min(path.len, srv.last_path_buf.len);
        @memcpy(srv.last_path_buf[0..plen], path[0..plen]);
        srv.last_path_len = plen;

        const hdr_start = if (first_crlf + 2 <= raw.len) first_crlf + 2 else raw.len;
        const hdr_end = std.mem.indexOf(u8, raw[hdr_start..], "\r\n\r\n") ?? (raw.len - hdr_start);
        const hlen = @min(hdr_end, srv.last_headers_buf.len);
        @memcpy(srv.last_headers_buf[0..hlen], raw[hdr_start .. hdr_start + hlen]);
        srv.last_headers_len = hlen;
        srv.req_count += 1;
    }

    if (std.mem.eql(u8, path, "/foo.html")) {
        const redir = "HTTP/1.1 302 Found\r\nLocation: /empty.html\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        writeAllFd(fd, redir);
        return;
    }

    let body: []const u8 = "<!doctype html><html><body></body></html>";
    if (std.mem.eql(u8, path, "/title.html")) {
        body = "<!doctype html><html><head><title>Woof-Woof</title></head><body></body></html>";
    } else if (std.mem.eql(u8, path, "/input/button.html")) {
        body = "<!doctype html><html><body><button onclick=\"window.result='Clicked';window.offsetX=event.offsetX;window.offsetY=event.offsetY;\">Click me</button><script>window.result='Was not clicked';</script></body></html>";
    } else if (std.mem.eql(u8, path, "/frames/frameset.html")) {
        body = "<!doctype html><html><frameset><frame src=\"/empty.html\"></frame></frameset></html>";
    } else if (std.mem.eql(u8, path, "/grid.html")) {
        body = "<!doctype html><html><head><style>body{margin:0;display:flex;flex-wrap:wrap;width:500px}div{width:50px;height:50px;background:#0a5;border:1px solid #fff;box-sizing:border-box}</style></head><body><div>1</div><div>2</div><div>3</div><div>4</div><div>5</div><div>6</div><div>7</div><div>8</div><div>9</div><div>10</div><div>11</div><div>12</div><div>13</div><div>14</div></body></html>";
    } else if (std.mem.eql(u8, path, "/rotate-z.html")) {
        body = "<!doctype html><html><head><style>@keyframes rot{from{transform:rotateZ(0deg)}to{transform:rotateZ(360deg)}}div{width:100px;height:100px;background:red;animation:rot 1s linear infinite}</style></head><body><div></div></body></html>";
    }

    let hdr_buf: [256]u8 = undefined;
    const hdr = std.fmt.bufPrint(
        &hdr_buf,
        "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n",
        .{body.len},
    ) catch return;
    writeAllFd(fd, hdr);
    writeAllFd(fd, body);
}
