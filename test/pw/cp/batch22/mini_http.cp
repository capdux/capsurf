// Lightweight POSIX HTTP/1.1 test server for batch22 Playwright CP suites.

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

fn sendResponseStatus(fd: i32, status: u16, status_text: []const u8, content_type: []const u8, body: []const u8) {
    let hdr_buf: [512]u8 = undefined;
    const hdr = std.fmt.bufPrint(
        &hdr_buf,
        "HTTP/1.1 {d} {s}\r\nContent-Type: {s}\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n",
        .{ status, status_text, content_type, body.len },
    ) catch return;
    writeAllFd(fd, hdr);
    if (body.len > 0) writeAllFd(fd, body);
}

fn sendResponse(fd: i32, content_type: []const u8, body: []const u8) {
    sendResponseStatus(fd, 200, "OK", content_type, body);
}

fn sendRedirect(fd: i32, location: []const u8) {
    let hdr_buf: [512]u8 = undefined;
    const hdr = std.fmt.bufPrint(
        &hdr_buf,
        "HTTP/1.1 302 Found\r\nLocation: {s}\r\nContent-Length: 0\r\nConnection: close\r\n\r\n",
        .{location},
    ) catch return;
    writeAllFd(fd, hdr);
}

fn sendChunked5100(fd: i32) {
    const hdr = "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nTransfer-Encoding: chunked\r\nConnection: close\r\n\r\n";
    writeAllFd(fd, hdr);
    let chunk_buf: [510]u8 = undefined;
    @memset(&chunk_buf, 'a');
    let i: u32 = 0;
    while (i < 10) : (i += 1) {
        writeAllFd(fd, "1fe\r\n");
        writeAllFd(fd, &chunk_buf);
        writeAllFd(fd, "\r\n");
    }
    writeAllFd(fd, "0\r\n\r\n");
}

pub struct MiniHttpServer {
    port: u16,
    listen_fd: i32 = -1,
    running: bool = false,
    thread: std.Thread? = null,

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
}

fn serverLoop(srv: *MiniHttpServer) {
    while (srv.running) {
        const client_fd = accept(srv.listen_fd, null, null);
        if (client_fd < 0) continue;
        if (!srv.running) {
            * = close(client_fd);
            break;
        }

        let req_buf: [4096]u8 = undefined;
        const n = unsafe { recv(client_fd, &req_buf, req_buf.len, 0) };
        if (n > 0) {
            const req = req_buf[0..@as(usize, @intCast(n))];
            let path: []const u8 = "/";
            if (sp1 := std.mem.indexOfScalar(u8, req, ' ')) {
                const rest = req[sp1 + 1..];
                if (sp2 := std.mem.indexOfScalar(u8, rest, ' ')) {
                    path = rest[0..sp2];
                }
            }

            if (std.mem.eql(u8, path, "/empty.html")) {
                sendResponse(client_fd, "text/html", "");
            } else if (std.mem.eql(u8, path, "/frames/one-frame.html")) {
                sendResponse(client_fd, "text/html", "<iframe src=\"/frames/frame.html\"></iframe>");
            } else if (std.mem.eql(u8, path, "/frames/frame.html")) {
                sendResponse(client_fd, "text/html", "<div>Hi, I'm frame</div>");
            } else if (std.mem.eql(u8, path, "/get")) {
                sendResponse(client_fd, "text/plain; charset=utf-8", "abc134");
            } else if (std.mem.eql(u8, path, "/simplezip.json")) {
                let payload: [5100]u8 = undefined;
                @memset(&payload, 'a');
                sendResponse(client_fd, "application/json", &payload);
            } else if (std.mem.eql(u8, path, "/chunked-simplezip.json")) {
                sendChunked5100(client_fd);
            } else if (std.mem.eql(u8, path, "/foo")) {
                sendRedirect(client_fd, "/bar");
            } else if (std.mem.eql(u8, path, "/bar")) {
                sendResponse(client_fd, "text/plain; charset=utf-8", "bar");
            } else if (std.mem.eql(u8, path, "/status/200")) {
                sendResponseStatus(client_fd, 200, "OK", "text/plain; charset=utf-8", "bar");
            } else if (std.mem.eql(u8, path, "/status/401")) {
                sendResponseStatus(client_fd, 401, "Unauthorized", "text/plain; charset=utf-8", "bar");
            } else if (std.mem.eql(u8, path, "/status/404")) {
                sendResponseStatus(client_fd, 404, "Not Found", "text/plain; charset=utf-8", "bar");
            } else if (std.mem.eql(u8, path, "/status/500")) {
                sendResponseStatus(client_fd, 500, "Internal Server Error", "text/plain; charset=utf-8", "bar");
            } else if (std.mem.eql(u8, path, "/one-style.html")) {
                sendResponse(client_fd, "text/html", "<link rel=\"stylesheet\" href=\"/one-style.css\">");
            } else if (std.mem.eql(u8, path, "/one-style.css")) {
                // Close immediately without sending response to simulate failed request
            } else if (std.mem.eql(u8, path, "/page-with-404-image.html")) {
                sendResponse(client_fd, "text/html", "<!DOCTYPE html><html><head><title>Page with Broken Image</title></head><body><img src=\"/broken-image.png\" /></body></html>");
            } else if (std.mem.eql(u8, path, "/broken-image.png")) {
                sendResponseStatus(client_fd, 404, "Not Found", "text/html", "<p>this should have a non-negative size</p>");
            } else if (std.mem.eql(u8, path, "/has-abandoned-fetch")) {
                sendResponse(client_fd, "text/html", "<!DOCTYPE html><html><head><title>t</title></head><body><script>fetch(\"./404\");</script></body></html>");
            } else if (std.mem.eql(u8, path, "/404")) {
                sendResponseStatus(client_fd, 404, "Not Found", "text/plain", "");
            } else {
                sendResponse(client_fd, "text/html", "<!DOCTYPE html><html><body>ok</body></html>");
            }
        }
        * = close(client_fd);
    }
}
