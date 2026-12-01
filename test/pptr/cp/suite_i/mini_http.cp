@c {
    fn socket(domain: i32, stype: i32, protocol: i32): i32;
    fn setsockopt(fd: i32, level: i32, optname: i32, optval: *const i32, optlen: u32): i32;
    fn bind(fd: i32, addr: *const u8, addrlen: u32): i32;
    fn listen(fd: i32, backlog: i32): i32;
    fn accept(fd: i32, addr: *!?, addrlen: *!?): i32;
    fn connect(fd: i32, addr: *const u8, addrlen: u32): i32;
    fn open(path: [*:0]const u8, flags: i32): i32;
    fn read(fd: i32, buf: *u8!, count: usize): isize;
    fn write(fd: i32, buf: *const u8!, count: usize): isize;
    fn close(fd: i32): i32;
}

const ASSETS_DIR: []const u8 = "/data/dev/capsurf/test/pptr/.puppeteer/test/assets";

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

fn contentTypeFor(path: []const u8): []const u8 {
    if (std.mem.endsWith(u8, path, ".css")) return "text/css; charset=utf-8";
    if (std.mem.endsWith(u8, path, ".js")) return "application/javascript; charset=utf-8";
    if (std.mem.endsWith(u8, path, ".json")) return "application/json; charset=utf-8";
    if (std.mem.endsWith(u8, path, ".ttf")) return "font/ttf";
    return "text/html; charset=utf-8";
}

fn extractRequestPath(req: []const u8): []const u8 {
    if (!std.mem.startsWith(u8, req, "GET ")) return "";
    const rest = req[4..];
    if (sp := std.mem.indexOfScalar(u8, rest, ' ')) {
        let path = rest[0..sp];
        if (q := std.mem.indexOfScalar(u8, path, '?')) {
            path = path[0..q];
        }
        return path;
    }
    return "";
}

fn miniHttpWorker(ctx: *MiniHttpCtx!) {
    let req_buf: [4096]u8 = undefined;
    let file_buf: [65536]u8 = undefined;
    let resp_buf: [70000]u8 = undefined;
    let path_buf: [512]u8 = undefined;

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
            const req_path = extractRequestPath(req);
            let resp: []const u8 = "";

            if (req_path.len > 0 && std.mem.indexOf(u8, req_path, "..") == null) {
                if (std.mem.eql(u8, req_path, "/empty.html")) {
                    const body = "<html><head><title>Empty</title></head><body></body></html>";
                    resp = std.fmt.bufPrint(
                        &resp_buf,
                        "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n{s}",
                        .{ body.len, body },
                    ) catch "";
                } else {
                    const fs_path = std.fmt.bufPrint(&path_buf, "{s}{s}\x00", .{ ASSETS_DIR, req_path }) catch "";
                    if (fs_path.len > 1) {
                        const ffd = unsafe { open(@as([*:0]const u8, @ptrCast(&path_buf[0])), 0) };
                        if (ffd >= 0) {
                            const fn_raw = unsafe { read(ffd, &file_buf[0], file_buf.len) };
                            * = close(ffd);
                            if (fn_raw >= 0) {
                                const body = file_buf[0..@as(usize, @intCast(fn_raw))];
                                const ctype = contentTypeFor(req_path);
                                resp = std.fmt.bufPrint(
                                    &resp_buf,
                                    "HTTP/1.1 200 OK\r\nContent-Type: {s}\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n{s}",
                                    .{ ctype, body.len, body },
                                ) catch "";
                            }
                        }
                    }
                }
            }

            if (resp.len == 0) {
                const body = "Not Found";
                resp = std.fmt.bufPrint(
                    &resp_buf,
                    "HTTP/1.1 404 Not Found\r\nContent-Type: text/plain\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n{s}",
                    .{ body.len, body },
                ) catch "";
            }

            if (resp.len > 0) {
                * = unsafe { write(client_fd, &resp[0], resp.len) };
            }
        }
        * = close(client_fd);
    }
}
