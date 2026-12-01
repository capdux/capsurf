import { nowMs, readVmHwmKb } from "./e2e_helpers";
import { runSuite as runNav } from "./test_e2e_navigation";
import { runSuite as runCookies } from "./test_e2e_storage_cookies";
import { runSuite as runWorker } from "./test_e2e_worker";
import { runSuite as runFrame } from "./test_e2e_frame";
import { runSuite as runPdfShot } from "./test_e2e_pdf_screenshot";
import { runSuite as runCdpBox } from "./test_e2e_cdp_box_scroll";

struct ThreadRes {
    ok: bool = false,
    ms: i64 = 0,
}

fn workerNav(res: *ThreadRes) {
    const t0 = nowMs();
    res.ok = runNav(19560, "/tmp/e2e-cp-19560");
    res.ms = nowMs() - t0;
}

fn workerCookies(res: *ThreadRes) {
    const t0 = nowMs();
    res.ok = runCookies(19561, "/tmp/e2e-cp-19561");
    res.ms = nowMs() - t0;
}

fn workerWorker(res: *ThreadRes) {
    const t0 = nowMs();
    res.ok = runWorker(19562, "/tmp/e2e-cp-19562");
    res.ms = nowMs() - t0;
}

fn workerFrame(res: *ThreadRes) {
    const t0 = nowMs();
    res.ok = runFrame(19563, "/tmp/e2e-cp-19563");
    res.ms = nowMs() - t0;
}

fn workerPdfShot(res: *ThreadRes) {
    const t0 = nowMs();
    res.ok = runPdfShot(19564, "/tmp/e2e-cp-19564");
    res.ms = nowMs() - t0;
}

fn workerCdpBox(res: *ThreadRes) {
    const t0 = nowMs();
    res.ok = runCdpBox(19565, "/tmp/e2e-cp-19565");
    res.ms = nowMs() - t0;
}

pub fn main() {
    let r1 = ThreadRes{};
    let r2 = ThreadRes{};
    let r3 = ThreadRes{};
    let r4 = ThreadRes{};
    let r5 = ThreadRes{};
    let r6 = ThreadRes{};

    const p0: i64 = nowMs();
    const th1: std.Thread = std.Thread.spawn(.{}, workerNav, .{&r1}) catch return;
    const th2: std.Thread = std.Thread.spawn(.{}, workerCookies, .{&r2}) catch return;
    const th3: std.Thread = std.Thread.spawn(.{}, workerWorker, .{&r3}) catch return;
    const th4: std.Thread = std.Thread.spawn(.{}, workerFrame, .{&r4}) catch return;
    const th5: std.Thread = std.Thread.spawn(.{}, workerPdfShot, .{&r5}) catch return;
    const th6: std.Thread = std.Thread.spawn(.{}, workerCdpBox, .{&r6}) catch return;

    th1.join();
    th2.join();
    th3.join();
    th4.join();
    th5.join();
    th6.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP PARALLEL (x6) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  nav={any}({d}ms) cookies={any}({d}ms) worker={any}({d}ms) frame={any}({d}ms) pdf_shot={any}({d}ms) cdp_box={any}({d}ms)\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms,
            r2.ok, r2.ms,
            r3.ok, r3.ms,
            r4.ok, r4.ms,
            r5.ok, r5.ms,
            r6.ok, r6.ms,
        },
    );
}
