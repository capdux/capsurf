@c {
    fn socket(domain: i32, stype: i32, protocol: i32): i32;
    fn setsockopt(fd: i32, level: i32, optname: i32, optval: *const i32, optlen: u32): i32;
    fn bind(fd: i32, addr: *const u8, addrlen: u32): i32;
    fn listen(fd: i32, backlog: i32): i32;
    fn accept(fd: i32, addr: *!?, addrlen: *!?): i32;
    fn connect(fd: i32, addr: *const u8, addrlen: u32): i32;
    fn read(fd: i32, buf: *u8!, count: usize): isize;
    fn write(fd: i32, buf: *const u8!, count: usize): isize;
    fn close(fd: i32): i32;
}

pub struct MiniHttpCtx {
    listen_fd: i32 = -1,
    stop_flag: bool = false,
}

pub struct MiniHttpServer {
    ctx: *MiniHttpCtx! = undefined,
    port: u16 = 0,
    started: bool = false,
    thread: std.Thread = undefined,

    pub static fn start(port: u16): MiniHttpServer! {
        const fd = socket(2, 1, 0);
        if (fd < 0) return error.SocketFailed;
        const one: i32 = 1;
        * = setsockopt(fd, 1, 2, &one, 4);
        const hi: u8 = @as(u8, @intCast((port >> 8) & 0xFF));
        const lo: u8 = @as(u8, @intCast(port & 0xFF));
        let addr: [16]u8 = [2, 0, hi, lo, 127, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0];
        if (bind(fd, &addr[0], 16) < 0) {
            * = close(fd);
            return error.BindFailed;
        }
        if (listen(fd, 16) < 0) {
            * = close(fd);
            return error.ListenFailed;
        }
        let ctx = std.heap.c_allocator.create(MiniHttpCtx) catch {
            * = close(fd);
            return error.OutOfMemory;
        };
        unsafe {
            ctx.* = MiniHttpCtx{
                listen_fd: fd,
                stop_flag: false,
            };
        }
        const th = std.Thread.spawn(.{ .stack_size = 4 * 1024 * 1024 }, miniHttpWorker, .{ctx}) catch |e| {
            * = close(fd);
            unsafe { std.heap.c_allocator.destroy(ctx); }
            return e;
        };
        return MiniHttpServer{
            ctx: ctx,
            port: port,
            started: true,
            thread: th,
        };
    }

    pub fn stop(*_) {
        if (!_.started) return;
        _.started = false;
        unsafe { _.ctx.stop_flag = true; }
        const wake_fd = socket(2, 1, 0);
        if (wake_fd >= 0) {
            const hi: u8 = @as(u8, @intCast((_.port >> 8) & 0xFF));
            const lo: u8 = @as(u8, @intCast(_.port & 0xFF));
            let addr: [16]u8 = [2, 0, hi, lo, 127, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0];
            * = connect(wake_fd, &addr[0], 16);
            * = close(wake_fd);
        }
        _.thread.join();
        unsafe {
            if (_.ctx.listen_fd >= 0) {
                * = close(_.ctx.listen_fd);
            }
            std.heap.c_allocator.destroy(_.ctx);
        }
    }
}

fn miniHttpWorker(ctx: *MiniHttpCtx!) {
    let req_buf: [4096]u8 = undefined;
    while (true) {
        const should_stop = unsafe { ctx.stop_flag };
        if (should_stop) break;
        const lfd = unsafe { ctx.listen_fd };
        const client_fd = accept(lfd, null, null);
        if (client_fd < 0) break;
        const should_stop_after = unsafe { ctx.stop_flag };
        if (should_stop_after) {
            * = close(client_fd);
            break;
        }
        const n = unsafe { read(client_fd, &req_buf[0], req_buf.len) };
        if (n > 0) {
            const req = req_buf[0..@as(usize, @intCast(n))];
            let resp_buf: [8192]u8 = undefined;
            let resp: []const u8 = "";

            if (std.mem.indexOf(u8, req, "GET /redirect ") != null) {
                resp = "HTTP/1.1 302 Found\r\nLocation: /empty.html\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            } else if (std.mem.indexOf(u8, req, "GET /auth ") != null) {
                if (std.mem.indexOf(u8, req, "Authorization: Basic ") != null) {
                    const body = "authenticated";
                    resp = std.fmt.bufPrint(
                        &resp_buf,
                        "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n{s}",
                        .{ body.len, body },
                    ) catch "";
                } else {
                    const body = "unauthorized";
                    resp = std.fmt.bufPrint(
                        &resp_buf,
                        "HTTP/1.1 401 Unauthorized\r\nWWW-Authenticate: Basic realm=\"Test\"\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n{s}",
                        .{ body.len, body },
                    ) catch "";
                }
            } else if (std.mem.indexOf(u8, req, "GET /echo-headers ") != null) {
                const body = req;
                resp = std.fmt.bufPrint(
                    &resp_buf,
                    "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n{s}",
                    .{ body.len, body },
                ) catch "";
            } else {
                let status_line: []const u8 = "200 OK";
                let content_type: []const u8 = "text/html; charset=utf-8";
                let body: []const u8 = "<html><head><title>Suite H</title></head><body><p>ok</p></body></html>";

                if (std.mem.indexOf(u8, req, "GET /empty.html") != null) {
                    body = "<html><head><title>Empty</title></head><body></body></html>";
                } else if (std.mem.indexOf(u8, req, "GET /title.html") != null) {
                    body = "<html><head><title>Woof-Woof</title></head><body><h1>Hello</h1></body></html>";
                } else if (std.mem.indexOf(u8, req, "GET /grid.html") != null) {
                    body = "<html><head><title>Grid</title><style>body{margin:0;background:#fff;width:800px;height:600px}.box{width:100px;height:100px;background:#09f}</style></head><body><div id=\"box\" class=\"box\">Box</div></body></html>";
                } else if (std.mem.indexOf(u8, req, "GET /one-style.html") != null) {
                    body = "<html><head><link rel=\"stylesheet\" href=\"/one-style.css\"></head><body><div>hello, world!</div></body></html>";
                } else if (std.mem.indexOf(u8, req, "GET /one-style.css") != null) {
                    content_type = "text/css";
                    body = "body { background-color: pink; }";
                } else if (std.mem.indexOf(u8, req, "GET /script.js") != null) {
                    content_type = "application/javascript";
                    body = "window.__loaded_script = true;";
                } else if (std.mem.indexOf(u8, req, "GET /data.json") != null) {
                    content_type = "application/json";
                    body = "{\"foo\":\"bar\",\"num\":42}";
                } else if (std.mem.indexOf(u8, req, "GET /404.html") != null) {
                    status_line = "404 Not Found";
                    body = "Not Found";
                }

                resp = std.fmt.bufPrint(
                    &resp_buf,
                    "HTTP/1.1 {s}\r\nContent-Type: {s}\r\nX-Custom-Header: suite-h\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n{s}",
                    .{ status_line, content_type, body.len, body },
                ) catch "";
            }
            if (resp.len > 0) {
                * = unsafe { write(client_fd, &resp[0], resp.len) };
            }
        }
        * = close(client_fd);
    }
}
