// Lightweight POSIX HTTP/1.1 test server for batch29 Playwright CP suites.
// Serves static files from /data/dev/capsurf/test/pw/.playwright/tests/assets/
// and handles dynamic test routes (/204, /cors, /coop.html, /fetch?... ).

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
    fn fopen(path: [*:0]const u8, mode: [*:0]const u8): *!?;
    fn fread(ptr: [*]u8!, size: usize, nmemb: usize, stream: *!): usize;
    fn fclose(stream: *!): i32;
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

fn sendResponse(fd: i32, status: []const u8, content_type: []const u8, extra_headers: []const u8, body: []const u8) {
    let hdr_buf: [1024]u8 = undefined;
    const hdr = std.fmt.bufPrint(
        &hdr_buf,
        "HTTP/1.1 {s}\r\nContent-Type: {s}\r\nContent-Length: {d}\r\n{s}Connection: close\r\n\r\n",
        .{ status, content_type, body.len, extra_headers },
    ) catch return;
    writeAllFd(fd, hdr);
    if (body.len > 0) {
        writeAllFd(fd, body);
    }
}

fn send204(fd: i32, extra_headers: []const u8) {
    let hdr_buf: [512]u8 = undefined;
    const hdr = std.fmt.bufPrint(
        &hdr_buf,
        "HTTP/1.1 204 No Content\r\n{s}Connection: close\r\n\r\n",
        .{extra_headers},
    ) catch return;
    writeAllFd(fd, hdr);
}

fn contentTypeFor(path: []const u8): []const u8 {
    if (std.mem.endsWith(u8, path, ".js") || std.mem.endsWith(u8, path, ".mjs")) return "application/javascript";
    if (std.mem.endsWith(u8, path, ".css")) return "text/css";
    if (std.mem.endsWith(u8, path, ".json")) return "application/json";
    if (std.mem.endsWith(u8, path, ".png")) return "image/png";
    if (std.mem.endsWith(u8, path, ".svg")) return "image/svg+xml";
    if (std.mem.endsWith(u8, path, ".txt")) return "text/plain";
    return "text/html";
}

fn serveAssetFile(fd: i32, rel_path: []const u8): bool {
    if (std.mem.indexOf(u8, rel_path, "..") != null) return false;
    let clean = rel_path;
    if (q := std.mem.indexOfScalar(u8, clean, '?')) {
        clean = clean[0..q];
    }
    if (std.mem.eql(u8, clean, "/") || clean.len == 0) {
        clean = "/empty.html";
    }
    let path_buf: [512]u8 = undefined;
    const full = std.fmt.bufPrint(
        &path_buf,
        "/data/dev/capsurf/test/pw/.playwright/tests/assets{s}",
        .{clean},
    ) catch return false;
    if (full.len >= path_buf.len) return false;
    path_buf[full.len] = 0;
    const full_ptr: [*:0]const u8 = unsafe { @ptrCast(&path_buf) };
    const fp = fopen(full_ptr, "rb") orelse return false;
    defer * = fclose(fp);

    let file_buf: [262144]u8 = undefined;
    const n = fread(&file_buf, 1, file_buf.len, fp);
    sendResponse(fd, "200 OK", contentTypeFor(clean), "", file_buf[0..n]);
    return true;
}

pub struct MiniHttpServer {
    port: u16,
    listen_fd: i32 = -1,
    running: bool = false,
    thread: std.Thread? = null,
    lock_flag: std.atomic.Value(bool) = std.atomic.Value(bool).init(false),
    req_count: u32 = 0,
    options_count: u32 = 0,
    post_count: u32 = 0,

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
        if (listen(fd, 32) < 0) {
            * = close(fd);
            return false;
        }
        _.listen_fd = fd;
        _.running = true;
        const th = std.Thread.spawn(.{ .stack_size = 4 * 1024 * 1024 }, serverLoop, .{_}) catch {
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

    if (!std.mem.eql(u8, path, "/favicon.ico")) {
        srv.lock();
        defer srv.unlock();
        srv.req_count += 1;
        if (std.mem.eql(u8, method, "OPTIONS")) {
            srv.options_count += 1;
        } else if (std.mem.eql(u8, method, "POST")) {
            srv.post_count += 1;
        }
    }

    if (std.mem.eql(u8, path, "/204")) {
        send204(fd, "Content-Type: text/plain\r\n");
        return;
    }

    if (std.mem.eql(u8, path, "/cors")) {
        if (std.mem.eql(u8, method, "OPTIONS")) {
            send204(
                fd,
                "Access-Control-Allow-Origin: *\r\nAccess-Control-Allow-Methods: GET, POST, PUT, OPTIONS\r\nAccess-Control-Allow-Headers: *\r\n",
            );
            return;
        }
        sendResponse(fd, "200 OK", "text/plain", "Access-Control-Allow-Origin: *\r\n", "Hello there!");
        return;
    }

    if (std.mem.eql(u8, path, "/coop.html")) {
        sendResponse(
            fd,
            "200 OK",
            "text/html",
            "Cross-Origin-Opener-Policy: same-origin\r\n",
            "<div>Hello there!</div><script>window.onload = () => console.log('onload')</script>",
        );
        return;
    }

    if (std.mem.startsWith(u8, path, "/fetch?")) {
        let body_buf: [256]u8 = undefined;
        const body = std.fmt.bufPrint(&body_buf, "url:http://127.0.0.1:{d}{s}", .{ srv.port, path }) catch "url:";
        sendResponse(fd, "200 OK", "text/plain", "", body);
        return;
    }

    if (serveAssetFile(fd, path)) {
        return;
    }

    sendResponse(
        fd,
        "200 OK",
        "text/html",
        "",
        "<!doctype html><html><head><title>empty</title></head><body><p>empty</p></body></html>",
    );
}
