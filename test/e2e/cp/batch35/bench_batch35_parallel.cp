import { nowMs, readVmHwmKb, readCmdline } from "./batch35_helpers";
import { runSuite as runGradientTileCount } from "./test_e2e_gradient_tile_count";
import { runSuite as runGridAbsposStaticPosition } from "./test_e2e_grid_abspos_static_position";
import { runSuite as runGridAutoRowContentSize } from "./test_e2e_grid_auto_row_content_size";
import { runSuite as runHeaderIntrinsicTamper } from "./test_e2e_header_intrinsic_tamper";

struct ThreadRes {
    ok: bool = true,
    ms: i64 = 0,
    ran: bool = false,
}

fn workerGradientTileCount(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runGradientTileCount(19554, "/tmp/e2e-cp-19554", case_filter);
    res.ms = nowMs() - t0;
}

fn workerGridAbsposStaticPosition(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runGridAbsposStaticPosition(19555, "/tmp/e2e-cp-19555", case_filter);
    res.ms = nowMs() - t0;
}

fn workerGridAutoRowContentSize(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runGridAutoRowContentSize(19556, "/tmp/e2e-cp-19556", case_filter);
    res.ms = nowMs() - t0;
}

fn workerHeaderIntrinsicTamper(res: *ThreadRes, case_filter: []const u8) {
    const t0 = nowMs();
    res.ran = true;
    res.ok = runHeaderIntrinsicTamper(19557, "/tmp/e2e-cp-19557", case_filter);
    res.ms = nowMs() - t0;
}

fn matchSuite(suite_filter: []const u8, name: []const u8): bool {
    if (suite_filter.len == 0) return true;
    return std.mem.indexOf(u8, name, suite_filter) != null;
}

pub fn main() {
    let suite_filter: []const u8 = "";
    let case_filter: []const u8 = "";

    let cmd_buf: [4096]u8 = undefined;
    const cmdline = readCmdline(&cmd_buf);
    let arg_it = std.mem.splitScalar(u8, cmdline, 0);
    while (arg := arg_it.next()) {
        if (std.mem.startsWith(u8, arg, "--suite=")) {
            suite_filter = arg["--suite=".len..];
        } else if (std.mem.startsWith(u8, arg, "--case=")) {
            case_filter = arg["--case=".len..];
        }
    }

    let r1 = ThreadRes{};
    let r2 = ThreadRes{};
    let r3 = ThreadRes{};
    let r4 = ThreadRes{};

    const cfg = std.Thread.SpawnConfig{ stack_size: 32 * 1024 * 1024 };
    const p0: i64 = nowMs();

    let th1: (std.Thread)? = null;
    let th2: (std.Thread)? = null;
    let th3: (std.Thread)? = null;
    let th4: (std.Thread)? = null;

    if (matchSuite(suite_filter, "gradient_tile_count")) {
        th1 = std.Thread.spawn(cfg, workerGradientTileCount, .{ &r1, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "grid_abspos_static_position")) {
        th2 = std.Thread.spawn(cfg, workerGridAbsposStaticPosition, .{ &r2, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "grid_auto_row_content_size")) {
        th3 = std.Thread.spawn(cfg, workerGridAutoRowContentSize, .{ &r3, case_filter }) catch null;
    }
    if (matchSuite(suite_filter, "header_intrinsic_tamper")) {
        th4 = std.Thread.spawn(cfg, workerHeaderIntrinsicTamper, .{ &r4, case_filter }) catch null;
    }

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const par_ms: i64 = nowMs() - p0;
    const hwm_kb: u64 = readVmHwmKb();
    const hwm_mb: f64 = @as(f64, @floatFromInt(hwm_kb)) / 1024.0;

    std.debug.print(
        "\n=== E2E CP BATCH35 PARALLEL (x4, 32MB stack) === total={d}ms | VmHWM={d}KB ({d:.2}MB)\n" ++
        "  gradient_tile_count={any}({d}ms,ran={any}) grid_abspos_static_position={any}({d}ms,ran={any}) grid_auto_row_content_size={any}({d}ms,ran={any}) header_intrinsic_tamper={any}({d}ms,ran={any})\n",
        .{
            par_ms, hwm_kb, hwm_mb,
            r1.ok, r1.ms, r1.ran,
            r2.ok, r2.ms, r2.ran,
            r3.ok, r3.ms, r3.ran,
            r4.ok, r4.ms, r4.ran,
        },
    );
}
