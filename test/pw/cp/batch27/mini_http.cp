// Lightweight POSIX HTTP/1.1 test server for batch27 Playwright CP suites.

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

fn sendHtml(fd: i32, body: []const u8) {
    let resp_buf: [4096]u8 = undefined;
    const resp = std.fmt.bufPrint(
        &resp_buf,
        "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n{s}",
        .{ body.len, body },
    ) catch return;
    writeAllFd(fd, resp);
}

fn sendHtmlCoep(fd: i32, body: []const u8) {
    let resp_buf: [4096]u8 = undefined;
    const resp = std.fmt.bufPrint(
        &resp_buf,
        "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nCross-Origin-Embedder-Policy: require-corp\r\nCross-Origin-Opener-Policy: same-origin\r\nCross-Origin-Resource-Policy: cross-origin\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n{s}",
        .{ body.len, body },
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

    if (std.mem.eql(u8, path, "/deep-shadow.html")) {
        sendHtml(
            fd,
            "<script>window.addEventListener('DOMContentLoaded', () => { const outer = document.createElement('section'); document.body.appendChild(outer); const root1 = document.createElement('div'); root1.setAttribute('id', 'root1'); outer.appendChild(root1); const shadowRoot1 = root1.attachShadow({mode: 'open'}); const span1 = document.createElement('span'); span1.setAttribute('data-testid', 'foo'); span1.textContent = 'Hello from root1'; shadowRoot1.appendChild(span1); const root2 = document.createElement('div'); shadowRoot1.appendChild(root2); const shadowRoot2 = root2.attachShadow({mode: 'open'}); const span2 = document.createElement('span'); span2.setAttribute('data-testid', 'foo'); span2.setAttribute('id', 'target'); span2.textContent = 'Hello from root2'; shadowRoot2.appendChild(span2); const root3 = document.createElement('div'); shadowRoot1.appendChild(root3); const shadowRoot3 = root3.attachShadow({mode: 'open'}); const span3 = document.createElement('span'); span3.setAttribute('data-testid', 'foo'); span3.textContent = 'Hello from root3'; shadowRoot3.appendChild(span3); const span4 = document.createElement('span'); span4.textContent = 'Hello from root3 #2'; span4.setAttribute('attr', 'value space'); shadowRoot3.appendChild(span4); });</script>",
        );
        return;
    }

    if (std.mem.eql(u8, path, "/frame/empty.html")) {
        sendHtml(fd, "<iframe src=\"iframe.html\" name=\"frame1\"></iframe>");
        return;
    }
    if (std.mem.eql(u8, path, "/frame/iframe.html")) {
        sendHtml(
            fd,
            "<html><div><button data-testid=\"buttonId\">Hello iframe</button><iframe src=\"iframe-2.html\"></iframe></div><span>1</span><span>2</span><label for=target>Name</label><input id=target type=text placeholder=Placeholder title=Title alt=Alternative></html>",
        );
        return;
    }
    if (std.mem.eql(u8, path, "/frame/iframe-2.html")) {
        sendHtml(fd, "<html><button>Hello nested iframe</button></html>");
        return;
    }
    if (std.mem.eql(u8, path, "/ambig/empty.html")) {
        sendHtml(
            fd,
            "<iframe src=\"iframe-1.html\"></iframe><iframe src=\"iframe-2.html\"></iframe><iframe src=\"iframe-3.html\"></iframe>",
        );
        return;
    }
    if (std.mem.eql(u8, path, "/ambig/iframe-1.html")) {
        sendHtml(fd, "<html><button>Hello from iframe-1.html</button></html>");
        return;
    }
    if (std.mem.eql(u8, path, "/ambig/iframe-2.html")) {
        sendHtml(fd, "<html><button>Hello from iframe-2.html</button></html>");
        return;
    }
    if (std.mem.eql(u8, path, "/ambig/iframe-3.html")) {
        sendHtml(fd, "<html><button>Hello from iframe-3.html</button></html>");
        return;
    }
    if (std.mem.eql(u8, path, "/coep/empty.html")) {
        sendHtmlCoep(
            fd,
            "<iframe src=\"btn.html\" allow=\"cross-origin-isolated; fullscreen\" sandbox=\"allow-same-origin allow-scripts allow-popups\"></iframe>",
        );
        return;
    }
    if (std.mem.eql(u8, path, "/coep/btn.html")) {
        sendHtmlCoep(fd, "<button onclick=\"window.__clicked=true\">Click target</button>");
        return;
    }

    sendHtml(fd, "<!doctype html><html><head><title>empty</title></head><body></body></html>");
}
