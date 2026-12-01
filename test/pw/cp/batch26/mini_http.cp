// Lightweight POSIX HTTP/1.1 test server for batch26 Playwright CP suites.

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

const OFFSCREEN_HTML: []const u8 =
    "<style>" ++
    "button { position: absolute; width: 100px; height: 20px; margin: 0; }" ++
    "body, html { margin: 0; padding: 0; height: 100%; width: 100%; position: relative; }" ++
    "div { position: absolute; left: 0; top: 0; right: 0; bottom: 0; }" ++
    "#btn0 { right: 0px; top: 0; }" ++
    "#btn1 { right: -10px; top: 25px; }" ++
    "#btn2 { right: -20px; top: 50px; }" ++
    "#btn3 { right: -30px; top: 75px; }" ++
    "#btn4 { right: -40px; top: 100px; }" ++
    "#btn5 { right: -50px; top: 125px; }" ++
    "#btn6 { right: -60px; top: 150px; }" ++
    "#btn7 { right: -70px; top: 175px; }" ++
    "#btn8 { right: -80px; top: 200px; }" ++
    "#btn9 { right: -90px; top: 225px; }" ++
    "#btn10 { right: -100px; top: 250px; }" ++
    "</style>" ++
    "<div>" ++
    "<button id=btn0>0</button><button id=btn1>1</button><button id=btn2>2</button>" ++
    "<button id=btn3>3</button><button id=btn4>4</button><button id=btn5>5</button>" ++
    "<button id=btn6>6</button><button id=btn7>7</button><button id=btn8>8</button>" ++
    "<button id=btn9>9</button><button id=btn10>10</button>" ++
    "</div>";

const TEXTAREA_HTML: []const u8 =
    "<!DOCTYPE html><html><head><title>Textarea test</title></head><body>" ++
    "<textarea spellcheck=\"false\"></textarea>" ++
    "<input></input>" ++
    "<div contenteditable=\"true\"></div>" ++
    "<div class=\"plain\">Plain div</div>" ++
    "<script>" ++
    "window.result = '';" ++
    "let textarea = document.querySelector('textarea');" ++
    "textarea.addEventListener('input', () => result = textarea.value, false);" ++
    "let input = document.querySelector('input');" ++
    "input.addEventListener('input', () => result = input.value, false);" ++
    "</script></body></html>";

const BUTTON_HTML: []const u8 =
    "<!DOCTYPE html><html><head><title>Button test</title></head><body>" ++
    "<button>Click target</button>" ++
    "<script>" ++
    "window.result = 'Was not clicked';" ++
    "document.querySelector('button').addEventListener('click', e => { result = 'Clicked'; }, false);" ++
    "</script></body></html>";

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

    if (std.mem.eql(u8, path, "/offscreenbuttons.html")) {
        sendResponse(fd, "text/html", OFFSCREEN_HTML);
    } else if (std.mem.eql(u8, path, "/input/textarea.html")) {
        sendResponse(fd, "text/html", TEXTAREA_HTML);
    } else if (std.mem.eql(u8, path, "/input/button.html")) {
        sendResponse(fd, "text/html", BUTTON_HTML);
    } else if (std.mem.endsWith(u8, path, ".js")) {
        sendResponse(fd, "application/javascript", "/* empty */");
    } else {
        sendResponse(fd, "text/html", "<!doctype html><html><head><title>empty</title></head><body><p>empty</p></body></html>");
    }
}
