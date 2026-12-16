#!/usr/bin/env python3
"""
CapSurf SESSION.md / SESSION_H.md 全量无损审计、修复与补录脚本（零遗漏、零截断、严格 1-to-1 配对）

1. 自动发现 /root/.agy/node3/.gemini/antigravity-cli/brain 下全部 /data/dev/capsurf 主会话
   transcript_full.jsonl（不硬编码会话 ID），使用 [conv:<short_id>:step:<N>] 幂等标记；
2. 覆盖 /root/.agy/comm/queue.db 中所有涉及 capsurf_agy 的入站/出站/deliveries 跨 AGY 工单，
   使用 [ticket:<task_id>] 无截断完整写入/修复；
3. 严格零截断、严格 1-to-1 配对（每条 USER_EXPLICIT 原文严格配对本轮至下一条 USER_EXPLICIT
   之间的主智能体终端完整回复）；
4. 按日期冷热分离：< today -> SESSION_H.md，>= today -> SESSION.md（两者仅保留本地，已 .gitignore）。
"""
import argparse
import datetime
import json
import re
import sqlite3
from pathlib import Path

ROOT = Path("/data/dev/capsurf")
SESSION_HOT = ROOT / "SESSION.md"
SESSION_HIST = ROOT / "SESSION_H.md"
QUEUE_DB = Path("/root/.agy/comm/queue.db")
BRAIN_DIR = Path("/root/.agy/node3/.gemini/antigravity-cli/brain")
LOCAL_TZ = datetime.timezone(datetime.timedelta(hours=11))


def discover_main_convs() -> list[str]:
    convs = []
    if not BRAIN_DIR.exists():
        return convs
    for d in sorted(BRAIN_DIR.iterdir()):
        tf = d / ".system_generated" / "logs" / "transcript_full.jsonl"
        if not tf.exists():
            continue
        head = tf.read_text(encoding="utf-8", errors="replace")[:20000]
        if "/data/dev/capsurf" not in head:
            continue
        has_user = False
        with tf.open("r", encoding="utf-8", errors="replace") as f:
            for line in f:
                if '"USER_EXPLICIT"' in line and '"USER_INPUT"' in line:
                    has_user = True
                    break
        if has_user:
            convs.append(d.name)
    return convs


def to_local_dt(iso_str: str) -> tuple[str, str]:
    if not iso_str:
        now = datetime.datetime.now(LOCAL_TZ)
        return now.strftime("%Y-%m-%d"), now.strftime("%Y-%m-%d %H:%M:%S")
    s = iso_str.strip()
    if s.endswith("Z"):
        s = s[:-1] + "+00:00"
    try:
        dt = datetime.datetime.fromisoformat(s)
        dt_local = dt.replace(tzinfo=LOCAL_TZ) if dt.tzinfo is None else dt.astimezone(LOCAL_TZ)
        return dt_local.strftime("%Y-%m-%d"), dt_local.strftime("%Y-%m-%d %H:%M:%S")
    except Exception:
        day = s[:10] if len(s) >= 10 else "2026-11-15"
        return day, s[:19].replace("T", " ")


def extract_user_body(raw: str) -> str:
    m = re.search(r"<USER_REQUEST>\s*(.*?)\s*</USER_REQUEST>", raw, re.S)
    return (m.group(1) if m else raw).strip()


def indent_quote(text: str) -> str:
    lines = text.splitlines() or [""]
    return "\n".join(f"  > {ln}" if ln.strip() else "  >" for ln in lines)


def load_transcript_turns(conv_id: str, tpath: Path):
    if not tpath.exists():
        return []
    conv_short = conv_id[:8]
    steps = []
    with tpath.open("r", encoding="utf-8", errors="replace") as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
            try:
                steps.append(json.loads(line))
            except Exception:
                continue

    turns = []
    for i, obj in enumerate(steps):
        if obj.get("type") == "USER_INPUT" and obj.get("source") == "USER_EXPLICIT":
            step_idx = obj.get("step_index")
            day, ts = to_local_dt(obj.get("created_at", ""))
            body = extract_user_body(obj.get("content", ""))
            if not body:
                continue
            terminal_replies = []
            fallback_reply = ""
            for j in range(i + 1, len(steps)):
                nxt = steps[j]
                if nxt.get("type") == "USER_INPUT" and nxt.get("source") == "USER_EXPLICIT":
                    break
                if nxt.get("type") == "PLANNER_RESPONSE":
                    c = (nxt.get("content") or "").strip()
                    has_tools = bool(nxt.get("tool_calls"))
                    if c:
                        if not fallback_reply:
                            fallback_reply = c
                        if not has_tools:
                            terminal_replies.append(c)
            reply = "\n\n---\n\n".join(terminal_replies) if terminal_replies else fallback_reply
            turns.append((conv_short, step_idx, day, ts, body, reply))
    return turns


def load_queue_tickets(db_path: Path):
    if not db_path.exists():
        return []
    conn = sqlite3.connect(str(db_path))
    cur = conn.cursor()
    cur.execute(
        """
        SELECT task_id, project, category, created_by, status, created_at, resolved_at, error_msg, note
        FROM tasks
        WHERE target_agy_json LIKE '%capsurf_agy%'
           OR created_by = 'capsurf_agy'
           OR task_id IN (SELECT DISTINCT task_id FROM deliveries WHERE target_agent = 'capsurf_agy')
           OR project = 'capsurf'
        ORDER BY created_at ASC
        """
    )
    rows = cur.fetchall()
    conn.close()
    return rows


def format_ticket_entry(row) -> tuple[str, str]:
    task_id, project, category, created_by, status, created_at, resolved_at, error_msg, note = row
    day, ts = to_local_dt(created_at or "")
    err_full = (error_msg or "(无报错摘要)").strip()
    note_full = (note or "(处理中/未填写结单备注)").strip()
    entry = (
        f"### {day}（跨 AGY 协作工单：`{task_id}`）[ticket:{task_id}]\n"
        f"- **工单来源**：`{created_by}`（项目 `{project}` / 分类 `{category}`） | 创建：`{ts}` | 状态：`{status}` | 结单：`{resolved_at or '进行中'}`\n"
        f"- **原始需求/报错全文**：\n"
        f"{indent_quote(err_full)}\n"
        f"- **完整结单与处理汇报**：\n"
        f"{indent_quote(note_full)}"
    )
    return day, entry


def format_turn_entry(conv_short: str, step_idx: int, day: str, ts: str, body: str, reply: str) -> str:
    marker = f"[conv:{conv_short}:step:{step_idx}]"
    reply_full = (reply or "(正在执行/待本轮结束落盘)").strip()
    return (
        f"### {day}（用户原始指令与完整回复 {ts}）{marker}\n"
        f"- **用户完整原始指令**：\n"
        f"{indent_quote(body)}\n"
        f"- **完整回复与执行汇报**：\n"
        f"{indent_quote(reply_full)}"
    )


def append_entries(target: Path, entries: list[str]):
    if not entries:
        return
    orig = target.read_text(encoding="utf-8", errors="replace") if target.exists() else ""
    sep = "\n\n" if orig and not orig.endswith("\n\n") else ("\n" if orig and not orig.endswith("\n") else "")
    if orig.endswith("\n") and not orig.endswith("\n\n"):
        sep = "\n"
    payload = "\n\n".join(entries) + "\n"
    target.write_text(orig + sep + payload, encoding="utf-8")


def repair_existing_tickets(target: Path, ticket_map: dict[str, tuple]) -> int:
    if not target.exists():
        return 0
    text = target.read_text(encoding="utf-8", errors="replace")
    lines = text.splitlines(keepends=True)
    out_parts = []
    cur = []
    repaired = 0

    def flush(sec_lines: list[str]):
        nonlocal repaired
        if not sec_lines:
            return
        sec = "".join(sec_lines)
        m = re.search(r"\[ticket:([^\]]+)\]", sec_lines[0])
        if m:
            tid = m.group(1)
            if tid in ticket_map and ("...(截断)" in sec or "（略）" in sec):
                _, new_sec = format_ticket_entry(ticket_map[tid])
                repaired += 1
                out_parts.append(new_sec + "\n\n")
                return
        out_parts.append(sec)

    for ln in lines:
        if ln.startswith("### "):
            flush(cur)
            cur = [ln]
        else:
            cur.append(ln)
    flush(cur)
    if repaired > 0:
        target.write_text("".join(out_parts).rstrip("\n") + "\n", encoding="utf-8")
    return repaired


def main():
    parser = argparse.ArgumentParser(description="Audit and losslessly backfill CapSurf SESSION.md & SESSION_H.md.")
    parser.add_argument("--convs", nargs="+", default=None, help="Conversation IDs (default: auto-discover all).")
    parser.add_argument("--today", type=str, default=datetime.datetime.now(LOCAL_TZ).strftime("%Y-%m-%d"))
    parser.add_argument("--check", action="store_true", help="Only audit without writing.")
    parser.add_argument("--repair-tickets", action="store_true", help="Replace truncated [ticket:ID] entries verbatim.")
    args = parser.parse_args()

    convs = args.convs or discover_main_convs()
    tickets = load_queue_tickets(QUEUE_DB)
    ticket_map = {row[0]: row for row in tickets}

    if args.repair_tickets and not args.check:
        r_hist = repair_existing_tickets(SESSION_HIST, ticket_map)
        r_hot = repair_existing_tickets(SESSION_HOT, ticket_map)
        print(f"[REPAIR_TICKETS_OK] SESSION_H.md={r_hist}, SESSION.md={r_hot}")

    hot_txt = SESSION_HOT.read_text(encoding="utf-8", errors="replace") if SESSION_HOT.exists() else ""
    hist_txt = SESSION_HIST.read_text(encoding="utf-8", errors="replace") if SESSION_HIST.exists() else ""
    combined = hot_txt + "\n" + hist_txt

    hist_ticket_entries = []
    hot_ticket_entries = []
    for row in tickets:
        task_id = row[0]
        if f"[ticket:{task_id}]" in combined:
            continue
        day, entry = format_ticket_entry(row)
        if day < args.today:
            hist_ticket_entries.append(entry)
        else:
            hot_ticket_entries.append(entry)

    all_turns = []
    for conv_id in convs:
        tpath = BRAIN_DIR / conv_id / ".system_generated" / "logs" / "transcript_full.jsonl"
        all_turns.extend(load_transcript_turns(conv_id, tpath))

    hist_user_entries = []
    hot_user_entries = []
    for conv_short, step_idx, day, ts, body, reply in all_turns:
        marker = f"[conv:{conv_short}:step:{step_idx}]"
        if marker in combined:
            continue
        entry = format_turn_entry(conv_short, step_idx, day, ts, body, reply)
        if day < args.today:
            hist_user_entries.append(entry)
        else:
            hot_user_entries.append(entry)

    trunc_hot = len(re.findall(r"\.\.\.\s*\(截断\)", hot_txt))
    trunc_hist = len(re.findall(r"\.\.\.\s*\(截断\)", hist_txt))

    print(
        f"[AUDIT] convs={len(convs)} ({','.join(c[:8] for c in convs)}) | "
        f"total_tickets={len(tickets)} missing_tickets={len(hist_ticket_entries)+len(hot_ticket_entries)} "
        f"(H={len(hist_ticket_entries)}, hot={len(hot_ticket_entries)}) | "
        f"total_turns={len(all_turns)} missing_turns={len(hist_user_entries)+len(hot_user_entries)} "
        f"(H={len(hist_user_entries)}, hot={len(hot_user_entries)}) | "
        f"trunc_markers: SESSION={trunc_hot}, SESSION_H={trunc_hist}"
    )

    if args.check:
        return

    append_entries(SESSION_HIST, hist_ticket_entries + hist_user_entries)
    append_entries(SESSION_HOT, hot_ticket_entries + hot_user_entries)
    print(
        f"[BACKFILL_OK] SESSION_H.md +{len(hist_ticket_entries)} tickets +{len(hist_user_entries)} turns | "
        f"SESSION.md +{len(hot_ticket_entries)} tickets +{len(hot_user_entries)} turns"
    )


if __name__ == "__main__":
    main()
