// Lightweight POSIX HTTP/1.1 test server for batch6 Playwright CP suites.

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
    let resp_buf: [8192]u8 = undefined;
    const resp = std.fmt.bufPrint(
        &resp_buf,
        "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n{s}",
        .{ body.len, body },
    ) catch return;
    writeAllFd(fd, resp);
}

fn sendPng(fd: i32) {
    const png_hdr = "HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nContent-Length: 4\r\nConnection: close\r\n\r\nPNG!";
    writeAllFd(fd, png_hdr);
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

    if (std.mem.eql(u8, path, "/input/button.html")) {
        sendHtml(
            fd,
            "<!DOCTYPE html><html><head><title>Button test</title></head><body>" ++
            "<button>Click target</button>" ++
            "<script>" ++
            "window.result = 'Was not clicked';" ++
            "window.bubbles = undefined;" ++
            "window.cancelable = undefined;" ++
            "window.composed = undefined;" ++
            "document.querySelector('button').addEventListener('click', e => {" ++
            "  window.result = 'Clicked';" ++
            "  window.bubbles = e.bubbles;" ++
            "  window.cancelable = e.cancelable;" ++
            "  window.composed = e.composed;" ++
            "}, false);" ++
            "</script></body></html>",
        );
        return;
    }

    if (std.mem.eql(u8, path, "/input/select.html")) {
        sendHtml(
            fd,
            "<!DOCTYPE html><html><head><title>Selection Test</title></head><body>" ++
            "<select>" ++
            "<option value=\"black\">Black</option>" ++
            "<option value=\"blue\">Blue</option>" ++
            "<option value=\"brown\">Brown</option>" ++
            "<option value=\"cyan\">Cyan</option>" ++
            "<option value=\"gray\">Gray</option>" ++
            "<option value=\"green\">Green</option>" ++
            "<option value=\"indigo\">Indigo</option>" ++
            "<option value=\"magenta\">Magenta</option>" ++
            "<option value=\"orange\">Orange</option>" ++
            "<option value=\"pink\">Pink</option>" ++
            "<option value=\"purple\">Purple</option>" ++
            "<option value=\"red\">Red</option>" ++
            "<option value=\"violet\">Violet</option>" ++
            "<option value=\"white\" id=\"whiteOption\">White</option>" ++
            "<option value=\"yellow\">Yellow</option>" ++
            "<option value=\"html\">&nbsp;HTML</option>" ++
            "</select>" ++
            "<script>" ++
            "window.result = { onInput: null, onChange: null, onBubblingChange: null, onBubblingInput: null };" ++
            "let select = document.querySelector('select');" ++
            "function makeEmpty() { for (let i = select.options.length - 1; i >= 0; --i) select.remove(i); }" ++
            "function makeMultiple() { select.setAttribute('multiple', true); }" ++
            "select.addEventListener('input', () => { result.onInput = Array.from(select.querySelectorAll('option:checked')).map(o => o.value); }, false);" ++
            "select.addEventListener('change', () => { result.onChange = Array.from(select.querySelectorAll('option:checked')).map(o => o.value); }, false);" ++
            "document.body.addEventListener('input', () => { result.onBubblingInput = Array.from(select.querySelectorAll('option:checked')).map(o => o.value); }, false);" ++
            "document.body.addEventListener('change', () => { result.onBubblingChange = Array.from(select.querySelectorAll('option:checked')).map(o => o.value); }, false);" ++
            "</script></body></html>",
        );
        return;
    }

    if (std.mem.eql(u8, path, "/drag-n-drop.html")) {
        sendHtml(
            fd,
            "<style>" ++
            "#source { position: absolute; left: 20px; top: 20px; width: 200px; height: 100px; }" ++
            "#target { position: absolute; left: 40px; top: 200px; width: 400px; height: 300px; }" ++
            "</style>" ++
            "<script>" ++
            "window.dragStarted = false; window.dropped = false;" ++
            "function dragstart_handler(ev) { window.dragStarted = true; if (ev.dataTransfer) ev.dataTransfer.setData('text/plain', ev.target.id); }" ++
            "function dragover_handler(ev) { ev.preventDefault(); }" ++
            "function drop_handler(ev) { window.dropped = true; ev.preventDefault(); const t = document.getElementById('target'); const s = document.getElementById('source'); if (t && s) t.appendChild(s); }" ++
            "</script>" ++
            "<body><div><p id=\"source\" ondragstart=\"dragstart_handler(event);\" draggable=\"true\">Source</p></div>" ++
            "<div id=\"target\" ondrop=\"drop_handler(event);\" ondragover=\"dragover_handler(event);\">Drop Zone</div></body>",
        );
        return;
    }

    if (std.mem.eql(u8, path, "/input/scrollable.html")) {
        sendHtml(fd, "<!DOCTYPE html><html><body style=\"height: 2000px;\"><div>Scrollable</div></body></html>");
        return;
    }

    if (std.mem.eql(u8, path, "/frames/frame.html")) {
        sendHtml(fd, "<!doctype html><html><head><title>frame</title></head><body><div>A frame</div></body></html>");
        return;
    }

    if (std.mem.eql(u8, path, "/frames/one-frame.html")) {
        sendHtml(fd, "<!doctype html><html><body><iframe name=\"one\" src=\"/frames/frame.html\"></iframe></body></html>");
        return;
    }

    if (std.mem.eql(u8, path, "/img.png")) {
        sendPng(fd);
        return;
    }

    sendHtml(fd, "<!doctype html><html><head><title>empty</title></head><body></body></html>");
}
