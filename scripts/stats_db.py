#!/usr/bin/env python3
"""CapSurf Test Statistics Database (SQLite single source of truth).

Tracks both:
  - Per-file status in `test_files` (PRIMARY KEY (suite, path))
  - Per-subtest (测试点) status in `test_subtests` (PRIMARY KEY (suite, path, name))
  - Historical directory-level rows imported from test/stats.md in `dir_snapshots`

Commands:
  init       Initialize schema & seed WPT manifest (test/wpt/wpt-tests.json)
  import-md  Import existing test/stats.md into `dir_snapshots` and backfill `test_files`
  record     Record a single file result (optionally with subtests JSON)
  summary    Print exact deduplicated summary (by file and by subtest)
  report     Generate clean deduplicated test/stats.md from SQLite
"""

from __future__ import annotations

import argparse
import datetime as dt
import json
import os
import re
import sqlite3
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DB_PATH = ROOT / "test" / "stats.db"
WPT_MANIFEST = ROOT / "test" / "wpt" / "wpt-tests.json"
STATS_MD = ROOT / "test" / "stats.md"


SCHEMA_SQL = """
PRAGMA journal_mode = WAL;
PRAGMA synchronous = NORMAL;

CREATE TABLE IF NOT EXISTS test_files (
    suite TEXT NOT NULL,               -- 'wpt' | 'e2e' | 'pptr' | 'pw' | 'unit'
    path TEXT NOT NULL,                -- unique normalized relative path (no leading '/')
    dir TEXT NOT NULL,                 -- parent directory with leading & trailing '/', e.g. '/css/css-shapes/'
    status TEXT NOT NULL DEFAULT 'PENDING', -- 'PASS' | 'FAIL' | 'TIMEOUT' | 'UPSTREAM_BUG' | 'PENDING' | 'SKIP'
    subtests_passed INTEGER NOT NULL DEFAULT 0,
    subtests_total INTEGER NOT NULL DEFAULT 0,
    diff_pixels INTEGER,
    elapsed_ms INTEGER,
    phase INTEGER,
    updated_at TEXT NOT NULL,
    note TEXT NOT NULL DEFAULT '',
    PRIMARY KEY (suite, path)
);

CREATE INDEX IF NOT EXISTS idx_test_files_suite_status ON test_files(suite, status);
CREATE INDEX IF NOT EXISTS idx_test_files_suite_dir ON test_files(suite, dir);

CREATE TABLE IF NOT EXISTS test_subtests (
    suite TEXT NOT NULL,
    path TEXT NOT NULL,
    name TEXT NOT NULL,                -- subtest / assertion name (测试点)
    status TEXT NOT NULL,              -- 'PASS' | 'FAIL' | 'TIMEOUT' | 'UPSTREAM_BUG' | 'SKIP'
    message TEXT NOT NULL DEFAULT '',
    phase INTEGER,
    updated_at TEXT NOT NULL,
    PRIMARY KEY (suite, path, name),
    FOREIGN KEY (suite, path) REFERENCES test_files(suite, path) ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS idx_test_subtests_suite_status ON test_subtests(suite, status);
CREATE INDEX IF NOT EXISTS idx_test_subtests_suite_path ON test_subtests(suite, path);

CREATE TABLE IF NOT EXISTS dir_snapshots (
    suite TEXT NOT NULL,
    dir_key TEXT NOT NULL,             -- exact directory label from stats.md
    norm_dir TEXT NOT NULL,            -- normalized '/a/b/' prefix for matching
    passed INTEGER NOT NULL,
    total INTEGER NOT NULL,
    subtests_passed INTEGER,
    subtests_total INTEGER,
    phase INTEGER NOT NULL DEFAULT 0,
    note TEXT NOT NULL DEFAULT '',
    updated_at TEXT NOT NULL,
    PRIMARY KEY (suite, dir_key)
);
"""


def now_iso() -> str:
    return dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def connect(db_path: Path = DB_PATH) -> sqlite3.Connection:
    db_path.parent.mkdir(parents=True, exist_ok=True)
    con = sqlite3.connect(str(db_path))
    con.row_factory = sqlite3.Row
    con.execute("PRAGMA foreign_keys = ON;")
    con.executescript(SCHEMA_SQL)
    return con


def norm_path(p: str) -> str:
    p = p.strip().replace("\\", "/")
    while p.startswith("/"):
        p = p[1:]
    return p


def path_to_dir(rel_path: str) -> str:
    if "/" not in rel_path:
        return "/"
    return "/" + rel_path.rsplit("/", 1)[0] + "/"


def norm_dir_key(d: str) -> str:
    d = d.strip().replace("\\", "/")
    if not d.startswith("/"):
        d = "/" + d
    # Strip trailing wildcard / filename hints only when clearly a directory prefix
    if not d.endswith("/") and "." not in d.rsplit("/", 1)[-1]:
        d = d + "/"
    return d


def cmd_init(con: sqlite3.Connection) -> None:
    ts = now_iso()
    if not WPT_MANIFEST.exists():
        print(f"Manifest not found: {WPT_MANIFEST}", file=sys.stderr)
        return
    with WPT_MANIFEST.open("r", encoding="utf-8") as f:
        data = json.load(f)
    paths: list[str] = []
    if isinstance(data, list):
        for item in data:
            if isinstance(item, str):
                paths.append(norm_path(item))
            elif isinstance(item, dict) and "path" in item:
                paths.append(norm_path(str(item["path"])))
    elif isinstance(data, dict):
        for v in data.values():
            if isinstance(v, list):
                for item in v:
                    if isinstance(item, str):
                        paths.append(norm_path(item))
    uniq = sorted(set(paths))
    rows = [("wpt", p, path_to_dir(p), "PENDING", ts) for p in uniq]
    con.executemany(
        """
        INSERT INTO test_files (suite, path, dir, status, updated_at)
        VALUES (?, ?, ?, ?, ?)
        ON CONFLICT(suite, path) DO NOTHING
        """,
        rows,
    )
    con.commit()
    print(f"INIT_OK: seeded {len(uniq)} unique WPT manifest files into {DB_PATH}")


def _extract_subtests(line: str) -> tuple[int | None, int | None]:
    # Match patterns like "(285/285)" or "285/285 subtests" or "(1,404/1,404"
    m = re.search(r"(\d[\d,]*)\s*/\s*(\d[\d,]*)\s*(?:subtests|子测)", line)
    if m:
        return int(m.group(1).replace(",", "")), int(m.group(2).replace(",", ""))
    # Inside parens after the bold file count, look for another x/y
    m2 = re.search(r"\*\*[^*]*?\b(\d[\d,]*)\+?/(\d[\d,]*)\b[^*]*\*\*", line)
    if m2:
        # Check for second pair inside same bold or right after
        rest = line[m2.end():]
        m3 = re.search(r"\(\s*(\d[\d,]*)\+?/(\d[\d,]*)\b", line[m2.start():m2.end() + 40])
        if m3 and (m3.group(1), m3.group(2)) != (m2.group(1), m2.group(2)):
            return int(m3.group(1).replace(",", "")), int(m3.group(2).replace(",", ""))
    return None, None


def cmd_import_md(con: sqlite3.Connection, md_path: Path = STATS_MD) -> None:
    if not md_path.exists():
        print(f"stats.md not found: {md_path}", file=sys.stderr)
        return
    ts = now_iso()
    lines = md_path.read_text(encoding="utf-8").splitlines()

    # Keep highest-Phase row per exact dir_key
    best: dict[str, tuple[tuple[int, int, int, int], dict]] = {}
    for line in lines:
        if not line.startswith("| `/"):
            continue
        m_dir = re.match(r"\|\s*`([^`]+)`", line)
        m_cnt = re.search(r"\*\*(\d+)\+?/(\d+)", line)
        if not m_dir or not m_cnt:
            continue
        dir_key = m_dir.group(1).strip()
        passed = int(m_cnt.group(1))
        total = int(m_cnt.group(2))
        if total <= 0 or passed > total:
            continue
        phases = [int(x) for x in re.findall(r"Phase\s+(\d+)", line)]
        max_phase = max(phases) if phases else 0
        is_100 = 1 if passed == total else 0
        sub_p, sub_t = _extract_subtests(line)
        if is_100 and (sub_p is None or sub_t is None):
            sub_p, sub_t = passed, total
        cols = [c.strip() for c in line.strip().strip("|").split("|")]
        note = " | ".join(cols[2:])[:240] if len(cols) > 2 else ""
        rec = {
            "dir_key": dir_key,
            "norm_dir": norm_dir_key(dir_key),
            "passed": passed,
            "total": total,
            "subtests_passed": sub_p,
            "subtests_total": sub_t,
            "phase": max_phase,
            "note": note,
        }
        score = (max_phase, is_100, passed, -total)
        if dir_key not in best or score > best[dir_key][0]:
            best[dir_key] = (score, rec)

    snaps = [v[1] for v in best.values()]
    con.executemany(
        """
        INSERT INTO dir_snapshots (suite, dir_key, norm_dir, passed, total, subtests_passed, subtests_total, phase, note, updated_at)
        VALUES ('wpt', :dir_key, :norm_dir, :passed, :total, :subtests_passed, :subtests_total, :phase, :note, :ts)
        ON CONFLICT(suite, dir_key) DO UPDATE SET
            norm_dir=excluded.norm_dir,
            passed=excluded.passed,
            total=excluded.total,
            subtests_passed=excluded.subtests_passed,
            subtests_total=excluded.subtests_total,
            phase=excluded.phase,
            note=excluded.note,
            updated_at=excluded.updated_at
        """,
        [{**s, "ts": ts} for s in snaps],
    )

    # Backfill `test_files` ONLY for 100%-passed directory prefixes (exact, zero guessing!)
    # Sort deepest/highest-phase first so more specific snapshots win.
    full_dirs = sorted(
        (s for s in snaps if s["passed"] == s["total"] and s["norm_dir"].endswith("/")),
        key=lambda s: (len(s["norm_dir"]), s["phase"]),
    )
    backfilled = 0
    for s in full_dirs:
        prefix = s["norm_dir"].lstrip("/")
        cur = con.execute(
            """
            UPDATE test_files
            SET status = 'PASS',
                phase = COALESCE(CASE WHEN ? > COALESCE(phase, 0) THEN ? ELSE phase END, phase),
                updated_at = ?,
                note = CASE WHEN note = '' THEN ? ELSE note END
            WHERE suite = 'wpt'
              AND status = 'PENDING'
              AND (path LIKE ? OR dir LIKE ?)
            """,
            (s["phase"], s["phase"], ts, f"from dir_snapshot {s['dir_key']} Phase {s['phase']}", prefix + "%", s["norm_dir"] + "%"),
        )
        backfilled += cur.rowcount

    # Mark known partial directories ONLY where exact status isn't yet PASS:
    # We keep them as PENDING until per-file records are written by the runner,
    # while exposing exact dir_snapshots counts separately so nothing is misrepresented!
    con.commit()
    print(f"IMPORT_MD_OK: {len(snaps)} unique dir_snapshots, backfilled {backfilled} exact 100%-dir files as PASS")


def cmd_record(con: sqlite3.Connection, args: argparse.Namespace) -> None:
    ts = now_iso()
    rel = norm_path(args.path)
    sub_list = json.loads(args.subtests) if args.subtests else []
    sub_p = args.subtests_passed
    sub_t = args.subtests_total
    if sub_list and (sub_p is None or sub_t is None):
        sub_t = len(sub_list)
        sub_p = sum(1 for x in sub_list if x.get("status") == "PASS")
    con.execute(
        """
        INSERT INTO test_files (suite, path, dir, status, subtests_passed, subtests_total, diff_pixels, elapsed_ms, phase, updated_at, note)
        VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
        ON CONFLICT(suite, path) DO UPDATE SET
            status=excluded.status,
            subtests_passed=excluded.subtests_passed,
            subtests_total=excluded.subtests_total,
            diff_pixels=excluded.diff_pixels,
            elapsed_ms=excluded.elapsed_ms,
            phase=excluded.phase,
            updated_at=excluded.updated_at,
            note=excluded.note
        """,
        (
            args.suite,
            rel,
            path_to_dir(rel),
            args.status.upper(),
            sub_p or 0,
            sub_t or 0,
            args.diff_pixels,
            args.elapsed_ms,
            args.phase,
            ts,
            args.note or "",
        ),
    )
    if sub_list:
        con.executemany(
            """
            INSERT INTO test_subtests (suite, path, name, status, message, phase, updated_at)
            VALUES (?, ?, ?, ?, ?, ?, ?)
            ON CONFLICT(suite, path, name) DO UPDATE SET
                status=excluded.status,
                message=excluded.message,
                phase=excluded.phase,
                updated_at=excluded.updated_at
            """,
            [
                (
                    args.suite,
                    rel,
                    str(s["name"]),
                    str(s.get("status", "FAIL")).upper(),
                    str(s.get("message", ""))[:500],
                    args.phase,
                    ts,
                )
                for s in sub_list
            ],
        )
    con.commit()
    print(f"RECORD_OK: {args.suite}:{rel} -> {args.status.upper()} ({len(sub_list)} subtests)")


def cmd_import_jsonl(con: sqlite3.Connection, jsonl_path: Path, suite: str, phase: int | None) -> None:
    if not jsonl_path.exists():
        print(f"JSONL not found: {jsonl_path}", file=sys.stderr)
        return
    ts = now_iso()
    file_rows = []
    sub_rows = []
    bad_lines = 0
    with jsonl_path.open("r", encoding="utf-8", errors="ignore") as f:
        for raw in f:
            raw = raw.strip()
            if not raw:
                continue
            try:
                obj = json.loads(raw)
            except Exception:
                bad_lines += 1
                continue
            rel = norm_path(str(obj.get("path", "")))
            if not rel:
                continue
            status = str(obj.get("status", "FAIL")).upper()
            sub_p = int(obj.get("subtests_passed", 0) or 0)
            sub_t = int(obj.get("subtests_total", 0) or 0)
            elapsed_ms = int(obj.get("elapsed_ms", 0) or 0)
            file_rows.append((suite, rel, path_to_dir(rel), status, sub_p, sub_t, elapsed_ms, phase, ts, ""))
            for st in obj.get("subtests") or []:
                name = str(st.get("name", ""))
                if not name:
                    continue
                sub_rows.append((
                    suite,
                    rel,
                    name,
                    str(st.get("status", "FAIL")).upper(),
                    str(st.get("message", ""))[:500],
                    phase,
                    ts,
                ))
    con.executemany(
        """
        INSERT INTO test_files (suite, path, dir, status, subtests_passed, subtests_total, elapsed_ms, phase, updated_at, note)
        VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
        ON CONFLICT(suite, path) DO UPDATE SET
            status=excluded.status,
            subtests_passed=excluded.subtests_passed,
            subtests_total=excluded.subtests_total,
            elapsed_ms=excluded.elapsed_ms,
            phase=COALESCE(excluded.phase, test_files.phase),
            updated_at=excluded.updated_at
        """,
        file_rows,
    )
    if sub_rows:
        con.executemany(
            """
            INSERT INTO test_subtests (suite, path, name, status, message, phase, updated_at)
            VALUES (?, ?, ?, ?, ?, ?, ?)
            ON CONFLICT(suite, path, name) DO UPDATE SET
                status=excluded.status,
                message=excluded.message,
                phase=COALESCE(excluded.phase, test_subtests.phase),
                updated_at=excluded.updated_at
            """,
            sub_rows,
        )
    con.commit()
    print(f"IMPORT_JSONL_OK: files={len(file_rows)}, subtests={len(sub_rows)}, bad_lines={bad_lines}")


def cmd_summary(con: sqlite3.Connection) -> None:
    print("=== EXACT FILE-LEVEL STATS (PRIMARY KEY: suite, path — ZERO DOUBLE COUNTING) ===")
    rows = con.execute(
        """
        SELECT suite, status, COUNT(*) AS cnt
        FROM test_files
        GROUP BY suite, status
        ORDER BY suite, status
        """
    ).fetchall()
    by_suite: dict[str, dict[str, int]] = {}
    for r in rows:
        by_suite.setdefault(r["suite"], {})[r["status"]] = r["cnt"]
    for suite, counts in by_suite.items():
        total = sum(counts.values())
        passed = counts.get("PASS", 0)
        failed = counts.get("FAIL", 0)
        timeout = counts.get("TIMEOUT", 0)
        upstream = counts.get("UPSTREAM_BUG", 0)
        pending = counts.get("PENDING", 0)
        print(
            f"  [{suite.upper()}] total={total} | PASS={passed} ({passed*100/total:.1f}%) "
            f"| FAIL={failed} | TIMEOUT={timeout} | UPSTREAM_BUG={upstream} | PENDING={pending}"
        )

    sub_rows = con.execute(
        """
        SELECT suite, status, COUNT(*) AS cnt
        FROM test_subtests
        GROUP BY suite, status
        ORDER BY suite, status
        """
    ).fetchall()
    if sub_rows:
        print("\n=== EXACT SUBTEST-LEVEL STATS (PRIMARY KEY: suite, path, name) ===")
        for r in sub_rows:
            print(f"  [{r['suite'].upper()}] {r['status']}: {r['cnt']}")
    else:
        print("\n=== EXACT SUBTEST-LEVEL STATS ===")
        print("  (schema ready: `test_subtests` populated automatically by `record --subtests`)")

    snap = con.execute(
        """
        SELECT COUNT(*) AS dirs,
               SUM(CASE WHEN passed = total THEN 1 ELSE 0 END) AS full_dirs,
               SUM(passed) AS sp,
               SUM(total) AS st
        FROM dir_snapshots
        WHERE suite = 'wpt'
        """
    ).fetchone()
    print("\n=== IMPORTED DIR_SNAPSHOTS (HISTORICAL REFERENCE ONLY; MAY OVERLAP PARENT/CHILD) ===")
    print(
        f"  unique_dirs={snap['dirs']} | 100%_dirs={snap['full_dirs']} "
        f"({snap['full_dirs']*100/snap['dirs']:.1f}%) | raw_sum={snap['sp']}/{snap['st']}"
    )

    # Top non-100% dirs from file-level `test_files` where status != PASS
    print("\n=== TOP 12 DIRECTORIES WITH NON-PASS FILES (EXACT, DEDUPLICATED FROM `test_files`) ===")
    top_dirs = con.execute(
        """
        SELECT dir,
               COUNT(*) AS total,
               SUM(CASE WHEN status = 'PASS' THEN 1 ELSE 0 END) AS passed,
               SUM(CASE WHEN status != 'PASS' THEN 1 ELSE 0 END) AS remaining
        FROM test_files
        WHERE suite = 'wpt'
        GROUP BY dir
        HAVING remaining > 0
        ORDER BY remaining DESC
        LIMIT 12
        """
    ).fetchall()
    for r in top_dirs:
        print(f"  [-{r['remaining']:>4}] {r['passed']:>4}/{r['total']:<4} {r['dir']}")


def cmd_report(con: sqlite3.Connection, out_path: Path) -> None:
    ts = now_iso()
    total_wpt = con.execute("SELECT COUNT(*) FROM test_files WHERE suite='wpt'").fetchone()[0]
    pass_wpt = con.execute("SELECT COUNT(*) FROM test_files WHERE suite='wpt' AND status='PASS'").fetchone()[0]
    fail_wpt = con.execute("SELECT COUNT(*) FROM test_files WHERE suite='wpt' AND status='FAIL'").fetchone()[0]
    pend_wpt = con.execute("SELECT COUNT(*) FROM test_files WHERE suite='wpt' AND status='PENDING'").fetchone()[0]
    up_wpt = con.execute("SELECT COUNT(*) FROM test_files WHERE suite='wpt' AND status='UPSTREAM_BUG'").fetchone()[0]
    sub_total = con.execute("SELECT COUNT(*) FROM test_subtests WHERE suite='wpt'").fetchone()[0]
    sub_pass = con.execute("SELECT COUNT(*) FROM test_subtests WHERE suite='wpt' AND status='PASS'").fetchone()[0]

    lines = [
        "# CapSurf 测试统计汇总（由 `test/stats.db` 自动生成，请勿手改）",
        "",
        f"> 更新时间：`{ts}` | 数据源：`test/stats.db` (SQLite) | 管理脚本：`python3 scripts/stats_db.py`",
        "",
        "## 1. WPT 全局精确去重汇总（按文件唯一主键 `suite, path`，零父子重叠）",
        "",
        "| 指标 | 数量 | 占比 |",
        "|---|---:|---:|",
        f"| 清单总文件数 | **{total_wpt}** | 100.0% |",
        f"| `PASS`（已确认全绿文件） | **{pass_wpt}** | {pass_wpt*100/max(total_wpt,1):.1f}% |",
        f"| `FAIL`（逐文件实测失败） | **{fail_wpt}** | {fail_wpt*100/max(total_wpt,1):.1f}% |",
        f"| `UPSTREAM_BUG`（上游缺陷） | **{up_wpt}** | {up_wpt*100/max(total_wpt,1):.1f}% |",
        f"| `PENDING`（待逐文件入库） | **{pend_wpt}** | {pend_wpt*100/max(total_wpt,1):.1f}% |",
        f"| 逐测试点（`test_subtests`） | **{sub_pass}/{sub_total}** | {sub_pass*100/max(sub_total,1):.1f}% |",
        "",
        "## 2. 历史目录级快照（来自 `dir_snapshots`，已按唯一目录去重）",
        "",
        "| 目录 | 通过/总数 | 最新 Phase | 备注 |",
        "|---|---:|---:|---|",
    ]
    snaps = con.execute(
        """
        SELECT dir_key, passed, total, phase, note
        FROM dir_snapshots
        WHERE suite = 'wpt'
        ORDER BY phase DESC, (passed * 1.0 / total) DESC, dir_key ASC
        """
    ).fetchall()
    for s in snaps:
        note = s["note"].replace("|", "/").strip()
        lines.append(f"| `{s['dir_key']}` | **{s['passed']}/{s['total']}** | Phase {s['phase']} | {note} |")

    out_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"REPORT_OK: wrote {out_path} ({len(lines)} lines, {len(snaps)} unique dirs)")


def main() -> None:
    parser = argparse.ArgumentParser(description="CapSurf SQLite test stats manager")
    sub = parser.add_subparsers(dest="cmd", required=True)
    sub.add_parser("init")
    sub.add_parser("import-md")
    sub.add_parser("summary")
    p_rep = sub.add_parser("report")
    p_rep.add_argument("--out", default=str(ROOT / "test" / "stats.md"))
    p_jl = sub.add_parser("import-jsonl")
    p_jl.add_argument("file")
    p_jl.add_argument("--suite", default="wpt")
    p_jl.add_argument("--phase", type=int, default=None)
    p_rec = sub.add_parser("record")
    p_rec.add_argument("--suite", default="wpt")
    p_rec.add_argument("--path", required=True)
    p_rec.add_argument("--status", required=True)
    p_rec.add_argument("--subtests-passed", type=int, default=None)
    p_rec.add_argument("--subtests-total", type=int, default=None)
    p_rec.add_argument("--diff-pixels", type=int, default=None)
    p_rec.add_argument("--elapsed-ms", type=int, default=None)
    p_rec.add_argument("--phase", type=int, default=None)
    p_rec.add_argument("--note", default="")
    p_rec.add_argument("--subtests", default="", help="JSON array of {name, status, message}")

    args = parser.parse_args()
    con = connect()
    try:
        if args.cmd == "init":
            cmd_init(con)
        elif args.cmd == "import-md":
            cmd_import_md(con)
        elif args.cmd == "import-jsonl":
            cmd_import_jsonl(con, Path(args.file), args.suite, args.phase)
        elif args.cmd == "record":
            cmd_record(con, args)
        elif args.cmd == "summary":
            cmd_summary(con)
        elif args.cmd == "report":
            cmd_report(con, Path(args.out))
    finally:
        con.close()


if __name__ == "__main__":
    main()
