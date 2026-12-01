// Lightweight POSIX HTTP/1.1 test server for batch13 Playwright CP suites.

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
    let resp_buf: [16384]u8 = undefined;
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

const GRID_HTML =
    "<script>\n" ++
    "document.addEventListener('DOMContentLoaded', function() {\n" ++
    "    function generatePalette(amount) {\n" ++
    "        var result = [];\n" ++
    "        var hueStep = 360 / amount;\n" ++
    "        for (var i = 0; i < amount; ++i)\n" ++
    "            result.push('hsl(' + (hueStep * i) + ', 100%, 90%)');\n" ++
    "        return result;\n" ++
    "    }\n" ++
    "    var palette = generatePalette(100);\n" ++
    "    for (var i = 0; i < 200; ++i) {\n" ++
    "        var box = document.createElement('div');\n" ++
    "        box.classList.add('box');\n" ++
    "        box.style.setProperty('background-color', palette[i % palette.length]);\n" ++
    "        document.body.appendChild(box);\n" ++
    "    }\n" ++
    "});\n" ++
    "</script>\n" ++
    "<style>\n" ++
    "body { margin: 0; padding: 0; }\n" ++
    ".box {\n" ++
    "    font-family: arial;\n" ++
    "    display: inline-flex;\n" ++
    "    align-items: center;\n" ++
    "    justify-content: center;\n" ++
    "    margin: 0;\n" ++
    "    padding: 0;\n" ++
    "    width: 50px;\n" ++
    "    height: 50px;\n" ++
    "    box-sizing: border-box;\n" ++
    "    border: 1px solid darkgray;\n" ++
    "}\n" ++
    "</style>";

const NESTED_FRAMES_HTML =
    "<style>body { display: flex; height: 500px; margin: 8px; } body iframe { flex-grow: 1; flex-shrink: 1; border: 0; background-color: green; }</style>" ++
    "<iframe src='./two-frames.html' name='2frames'></iframe>" ++
    "<iframe src='./frame.html' name='aframe'></iframe>";

const TWO_FRAMES_HTML =
    "<style>body { display: flex; flex-direction: column; height: 400px; margin: 8px; } body iframe { flex-grow: 1; flex-shrink: 1; border: 0; }</style>" ++
    "<iframe src='./frame.html' name='uno'></iframe>" ++
    "<iframe src='./frame.html' name='dos'></iframe>";

const FRAME_HTML =
    "<!DOCTYPE html><style>body { height: 100px; margin: 8px; border: 0; background-color: #555; } div { line-height: 18px; }</style><div>Hi, I'm frame</div>";

const BUTTON_HTML =
    "<!DOCTYPE html><html><head><title>Button test</title></head><body>" ++
    "<button>Click target</button>" ++
    "<script>\n" ++
    "window.result = 'Was not clicked';\n" ++
    "document.querySelector('button').addEventListener('click', e => {\n" ++
    "  window.result = 'Clicked';\n" ++
    "}, false);\n" ++
    "</script></body></html>";

const SHADOW_HTML =
    "<script>\n" ++
    "let h1 = null;\n" ++
    "window.button = null;\n" ++
    "let clicked = false;\n" ++
    "window.addEventListener('DOMContentLoaded', () => {\n" ++
    "  const shadowRoot = document.body.attachShadow({mode: 'open'});\n" ++
    "  h1 = document.createElement('h1');\n" ++
    "  h1.textContent = 'Hellow Shadow DOM v1';\n" ++
    "  button = document.createElement('button');\n" ++
    "  button.textContent = 'Click';\n" ++
    "  button.addEventListener('click', () => clicked = true);\n" ++
    "  shadowRoot.appendChild(h1);\n" ++
    "  shadowRoot.appendChild(button);\n" ++
    "});\n" ++
    "</script>";

const DOM_HTML =
    "<div id=\"outer\" name=\"value\"><div id=\"inner\">Text,\nmore text</div></div>" ++
    "<input id=\"check\" type=checkbox checked foo=\"bar&quot;\">\n" ++
    "<input id=\"input\"></input>\n" ++
    "<textarea id=\"textarea\"></textarea>\n" ++
    "<select id=\"select\"><option></option><option value=\"foo\"></option></select>";

const SCROLLABLE_HTML =
    "<!DOCTYPE html><html><head><title>Scrollable test</title></head><body><script>\n" ++
    "for (let i = 0; i < 100; i++) {\n" ++
    "  let button = document.createElement('button');\n" ++
    "  button.textContent = i + ': not clicked';\n" ++
    "  button.id = 'button-' + i;\n" ++
    "  button.onclick = () => button.textContent = 'clicked';\n" ++
    "  document.body.appendChild(button);\n" ++
    "  document.body.appendChild(document.createElement('br'));\n" ++
    "}\n" ++
    "</script></body></html>";

const TEXTAREA_HTML =
    "<!DOCTYPE html><html><head><title>Textarea test</title></head><body>" ++
    "<textarea spellcheck=\"false\"></textarea><input></input>" ++
    "<div contenteditable=\"true\"></div><div class=\"plain\">Plain div</div>" ++
    "<script>\n" ++
    "window.result = '';\n" ++
    "let textarea = document.querySelector('textarea');\n" ++
    "textarea.addEventListener('input', () => window.result = textarea.value, false);\n" ++
    "let input = document.querySelector('input');\n" ++
    "input.addEventListener('input', () => window.result = input.value, false);\n" ++
    "</script></body></html>";

const SELECT_HTML =
    "<!DOCTYPE html><html><head><title>Selection Test</title></head><body>" ++
    "<select><option value=\"black\">Black</option><option value=\"blue\">Blue</option><option value=\"red\">Red</option></select>" ++
    "<script>\n" ++
    "window.result = { onInput: null, onChange: null };\n" ++
    "let select = document.querySelector('select');\n" ++
    "select.addEventListener('input', () => { window.result.onInput = Array.from(select.querySelectorAll('option:checked')).map(o => o.value); }, false);\n" ++
    "select.addEventListener('change', () => { window.result.onChange = Array.from(select.querySelectorAll('option:checked')).map(o => o.value); }, false);\n" ++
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
        srv.req_count += 1;
        srv.unlock();
    }

    if (std.mem.eql(u8, path, "/grid.html")) {
        sendHtml(fd, GRID_HTML);
        return;
    }
    if (std.mem.eql(u8, path, "/frames/nested-frames.html")) {
        sendHtml(fd, NESTED_FRAMES_HTML);
        return;
    }
    if (std.mem.eql(u8, path, "/frames/two-frames.html")) {
        sendHtml(fd, TWO_FRAMES_HTML);
        return;
    }
    if (std.mem.eql(u8, path, "/frames/frame.html")) {
        sendHtml(fd, FRAME_HTML);
        return;
    }
    if (std.mem.eql(u8, path, "/input/button.html")) {
        sendHtml(fd, BUTTON_HTML);
        return;
    }
    if (std.mem.eql(u8, path, "/shadow.html")) {
        sendHtml(fd, SHADOW_HTML);
        return;
    }
    if (std.mem.eql(u8, path, "/dom.html")) {
        sendHtml(fd, DOM_HTML);
        return;
    }
    if (std.mem.eql(u8, path, "/input/scrollable.html")) {
        sendHtml(fd, SCROLLABLE_HTML);
        return;
    }
    if (std.mem.eql(u8, path, "/input/textarea.html")) {
        sendHtml(fd, TEXTAREA_HTML);
        return;
    }
    if (std.mem.eql(u8, path, "/input/select.html")) {
        sendHtml(fd, SELECT_HTML);
        return;
    }
    if (std.mem.startsWith(u8, path, "/empty.html")) {
        sendHtml(fd, "<!doctype html><html><head><title>empty</title></head><body></body></html>");
        return;
    }

    sendHtml(fd, "<!doctype html><html><head><title>page</title></head><body>ok</body></html>");
}
