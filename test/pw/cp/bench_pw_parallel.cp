import { runSuite as runCheck } from "./suite_a/test_page_check";
import { runSuite as runFocus } from "./suite_a/test_page_focus";
import { runSuite as runMouse } from "./suite_b/test_page_mouse";
import { runSuite as runLocator } from "./suite_b/test_locator_misc_1";

@c {
    struct Timespec {
        tv_sec: i64,
        tv_nsec: i64,
    }
    fn clock_gettime(clk_id: i32, tp: *Timespec): i32;
}

fn nowMs(): i64 {
    let ts = Timespec{ tv_sec: 0, tv_nsec: 0 };
    * = clock_gettime(1, *ts);
    return ts.tv_sec * 1000 + @divTrunc(ts.tv_nsec, 1_000_000);
}

struct ThreadRes {
    ok: bool = false,
    ms: i64 = 0,
}

fn workerCheck(res: *ThreadRes) {
    const t0 = nowMs();
    res.ok = runCheck(19464, "/tmp/pw-cp-19464");
    res.ms = nowMs() - t0;
}

fn workerFocus(res: *ThreadRes) {
    const t0 = nowMs();
    res.ok = runFocus(19465, "/tmp/pw-cp-19465");
    res.ms = nowMs() - t0;
}

fn workerMouse(res: *ThreadRes) {
    const t0 = nowMs();
    res.ok = runMouse(19466, "/tmp/pw-cp-19466");
    res.ms = nowMs() - t0;
}

fn workerLocator(res: *ThreadRes) {
    const t0 = nowMs();
    res.ok = runLocator(19467, "/tmp/pw-cp-19467");
    res.ms = nowMs() - t0;
}

pub fn main() {
    // 1. 串行跑 4 套件
    const s0: i64 = nowMs();
    const ok1: bool = runCheck(19460, "/tmp/pw-cp-19460");
    const t1: i64 = nowMs() - s0;

    const s1: i64 = nowMs();
    const ok2: bool = runFocus(19461, "/tmp/pw-cp-19461");
    const t2: i64 = nowMs() - s1;

    const s2: i64 = nowMs();
    const ok3: bool = runMouse(19462, "/tmp/pw-cp-19462");
    const t3: i64 = nowMs() - s2;

    const s3: i64 = nowMs();
    const ok4: bool = runLocator(19463, "/tmp/pw-cp-19463");
    const t4: i64 = nowMs() - s3;

    const serial_ms: i64 = nowMs() - s0;
    std.debug.print(
        "=== PW CP SERIAL === total={d}ms | check={any}({d}ms) focus={any}({d}ms) mouse={any}({d}ms) locator={any}({d}ms)\n",
        .{ serial_ms, ok1, t1, ok2, t2, ok3, t3, ok4, t4 },
    );

    // 2. std.Thread.spawn x4 并发
    let r1: ThreadRes = ThreadRes{};
    let r2: ThreadRes = ThreadRes{};
    let r3: ThreadRes = ThreadRes{};
    let r4: ThreadRes = ThreadRes{};

    const p0: i64 = nowMs();
    const th1: std.Thread = std.Thread.spawn(.{}, workerCheck, .{&r1}) catch return;
    const th2: std.Thread = std.Thread.spawn(.{}, workerFocus, .{&r2}) catch return;
    const th3: std.Thread = std.Thread.spawn(.{}, workerMouse, .{&r3}) catch return;
    const th4: std.Thread = std.Thread.spawn(.{}, workerLocator, .{&r4}) catch return;
    th1.join();
    th2.join();
    th3.join();
    th4.join();
    const par_ms: i64 = nowMs() - p0;
    std.debug.print(
        "=== PW CP PARALLEL (x4) === total={d}ms | check={any}({d}ms) focus={any}({d}ms) mouse={any}({d}ms) locator={any}({d}ms)\n",
        .{ par_ms, r1.ok, r1.ms, r2.ok, r2.ms, r3.ok, r3.ms, r4.ok, r4.ms },
    );
}
