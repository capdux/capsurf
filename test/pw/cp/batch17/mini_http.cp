// Lightweight POSIX HTTP/1.1 test server for batch17 Playwright CP suites.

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
    let resp_buf: [4096]u8 = undefined;
    const resp = std.fmt.bufPrint(
        &resp_buf,
        "HTTP/1.1 200 OK\r\nContent-Type: {s}\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n{s}",
        .{ content_type, body.len, body },
    ) catch return;
    writeAllFd(fd, resp);
}

fn sendHtml(fd: i32, body: []const u8) {
    sendResponse(fd, "text/html", body);
}

fn sendJs(fd: i32, body: []const u8) {
    sendResponse(fd, "application/javascript", body);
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

const DRAG_N_DROP_HTML: []const u8 =
    "<!doctype html><html><head><title>Drag n Drop</title>" ++
    "<style>body{margin:0;padding:0}#source{width:100px;height:50px;background:red;}" ++
    "#target{width:200px;height:200px;margin-top:100px;background:blue;}</style></head>" ++
    "<body><div id=\"source\" draggable=\"true\">drag me</div><div id=\"target\">drop here</div>" ++
    "<script>" ++
    "const s=document.getElementById('source');const t=document.getElementById('target');" ++
    "s.addEventListener('dragstart',e=>{e.dataTransfer&&e.dataTransfer.setData('text/plain','source');});" ++
    "t.addEventListener('dragover',e=>e.preventDefault());" ++
    "t.addEventListener('drop',e=>{e.preventDefault();t.appendChild(s);});" ++
    "</script></body></html>";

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

    if (std.mem.eql(u8, path, "/drag-n-drop.html")) {
        sendHtml(fd, DRAG_N_DROP_HTML);
        return;
    }
    if (std.mem.eql(u8, path, "/input/fileupload.html")) {
        sendHtml(fd, "<!doctype html><html><body><input type=\"file\"></body></html>");
        return;
    }
    if (std.mem.eql(u8, path, "/input/fileupload-multi.html")) {
        sendHtml(fd, "<!doctype html><html><body><input type=\"file\" multiple></body></html>");
        return;
    }
    if (std.mem.eql(u8, path, "/worker/worker.html")) {
        sendHtml(fd, "<!doctype html><html><body><script>window.worker = new Worker('/worker/worker.js');</script></body></html>");
        return;
    }
    if (std.mem.eql(u8, path, "/worker/worker.js")) {
        sendJs(fd, "self.workerFunction = function() { return 'worker function result'; }; console.log('worker ready');");
        return;
    }
    if (std.mem.eql(u8, path, "/frames/frame.html")) {
        sendHtml(fd, "<!doctype html><html><head><title>frame</title></head><body><input type=\"file\"></body></html>");
        return;
    }
    if (std.mem.eql(u8, path, "/frames/one-frame.html")) {
        sendHtml(fd, "<!doctype html><html><body><iframe name=\"one\" src=\"/frames/frame.html\"></iframe></body></html>");
        return;
    }

    sendHtml(fd, "<!doctype html><html><head><title>empty</title></head><body><p>empty</p></body></html>");
}
