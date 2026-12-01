// Lightweight POSIX HTTP/1.1 test server for batch15 Playwright CP suites.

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

fn sendHtml(fd: i32, body: []const u8) {
    sendResponse(fd, "text/html; charset=utf-8", body);
}

pub struct MiniHttpServer {
    port: u16,
    listen_fd: i32 = -1,
    running: bool = false,
    thread: std.Thread? = null,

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
}

fn serverLoop(srv: *MiniHttpServer) {
    while (srv.running) {
        const cfd = accept(srv.listen_fd, null, null);
        if (cfd < 0) break;
        if (!srv.running) {
            * = close(cfd);
            break;
        }
        handleConn(cfd);
        * = close(cfd);
    }
}

fn handleConn(fd: i32) {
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

    if (std.mem.eql(u8, path, "/deep-shadow.html")) {
        sendHtml(
            fd,
            "<script>\nwindow.addEventListener('DOMContentLoaded', () => {\n  const outer = document.createElement('section');\n  document.body.appendChild(outer);\n  const root1 = document.createElement('div');\n  root1.setAttribute('id', 'root1');\n  outer.appendChild(root1);\n  const shadowRoot1 = root1.attachShadow({mode: 'open'});\n  const span1 = document.createElement('span');\n  span1.setAttribute('data-testid', 'foo');\n  span1.textContent = 'Hello from root1';\n  shadowRoot1.appendChild(span1);\n  const root2 = document.createElement('div');\n  shadowRoot1.appendChild(root2);\n  const shadowRoot2 = root2.attachShadow({mode: 'open'});\n  const span2 = document.createElement('span');\n  span2.setAttribute('data-testid', 'foo');\n  span2.setAttribute('id', 'target');\n  span2.textContent = 'Hello from root2';\n  shadowRoot2.appendChild(span2);\n  const root3 = document.createElement('div');\n  shadowRoot1.appendChild(root3);\n  const shadowRoot3 = root3.attachShadow({mode: 'open'});\n  const span3 = document.createElement('span');\n  span3.setAttribute('data-testid', 'foo');\n  span3.textContent = 'Hello from root3';\n  shadowRoot3.appendChild(span3);\n  const span4 = document.createElement('span');\n  span4.textContent = 'Hello from root3 #2';\n  span4.setAttribute('attr', 'value space');\n  shadowRoot3.appendChild(span4);\n});\n</script>",
        );
        return;
    }

    if (std.mem.eql(u8, path, "/input/scrollable.html")) {
        sendHtml(
            fd,
            "<!DOCTYPE html><html><head><title>Scrollable test</title></head><body><script>for (let i = 0; i < 100; i++) { let button = document.createElement('button'); button.textContent = i + ': not clicked'; button.id = 'button-' + i; document.body.appendChild(button); document.body.appendChild(document.createElement('br')); }</script></body></html>",
        );
        return;
    }

    if (std.mem.startsWith(u8, path, "/empty.html")) {
        sendHtml(fd, "<!doctype html><html><head><title>empty</title></head><body></body></html>");
        return;
    }

    sendHtml(fd, "<!doctype html><html><head><title>page</title></head><body>ok</body></html>");
}
