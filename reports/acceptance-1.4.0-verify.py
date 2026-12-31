# -*- coding: utf-8 -*-
"""FluxPhrase 1.4.0 导入/导出真机验收（全部使用合成夹具，不碰真机 phrases.yaml）。

被测 exe : build\\Release\\FluxPhrase.exe
合成夹具 : reports\\fixture-1.4.0\\{src-lib,empty-lib,merge-lib}
输出报告 : reports\\release-v1.4.0-acceptance.md
"""
import os
import subprocess
import sys
import time

ROOT = r"F:\soft\00selfmade\fluxphrase"
EXE = os.path.join(ROOT, "build", "Release", "FluxPhrase.exe")
WORK = os.path.join(ROOT, "reports", "fixture-1.4.0")
REPORT = os.path.join(ROOT, "reports", "release-v1.4.0-acceptance.md")

SRC_DIR = os.path.join(WORK, "src-lib")
EMPTY_DIR = os.path.join(WORK, "empty-lib")
MERGE_DIR = os.path.join(WORK, "merge-lib")
A_YAML = os.path.join(WORK, "exported-A.yaml")
B_YAML = os.path.join(WORK, "exported-B.yaml")
C_YAML = os.path.join(WORK, "exported-C.yaml")

RESULTS = []


def rec(name, ok, detail=""):
    RESULTS.append((name, bool(ok), detail))
    print(("PASS " if ok else "FAIL ") + name + (" :: " + detail if detail else ""))
    return bool(ok)


def parse_scalar(v):
    v = v.strip()
    if len(v) >= 2 and v[0] == '"' and v[-1] == '"':
        return v[1:-1].replace('\\"', '"').replace("\\\\", "\\")
    if len(v) >= 2 and v[0] == "'" and v[-1] == "'":
        return v[1:-1].replace("''", "'")
    if v == "":
        return ""
    try:
        return int(v)
    except ValueError:
        return v


def parse_yaml(path):
    """只覆盖本项目 emitter 产出的扁平结构（顶层键 + 两层序列）。"""
    with open(path, "r", encoding="utf-8-sig") as f:
        lines = f.read().splitlines()
    root = {}
    cur_list = None
    cur_item = None
    for raw in lines:
        if not raw.strip() or raw.strip().startswith("#"):
            continue
        indent = len(raw) - len(raw.lstrip(" "))
        line = raw.strip()
        if indent == 0:
            if ":" not in line:
                continue
            k, _, v = line.partition(":")
            k, v = k.strip(), v.strip()
            if v == "":
                cur_list = []
                root[k] = cur_list
                cur_item = None
            else:
                root[k] = parse_scalar(v)
                cur_list = None
        elif line.startswith("- "):
            if cur_list is None:
                continue
            cur_item = {}
            cur_list.append(cur_item)
            k, _, v = line[2:].strip().partition(":")
            cur_item[k.strip()] = parse_scalar(v.strip())
        else:
            if cur_item is None:
                continue
            k, _, v = line.partition(":")
            cur_item[k.strip()] = parse_scalar(v.strip())
    return root


def write_native_yaml(path, cats, phrases, next_id, fmt=None):
    lines = []
    if fmt:
        lines.append("format: %s" % fmt)
    lines.append("version: 1")
    lines.append("next_id: %d" % next_id)
    lines.append("categories:")
    for c in cats:
        lines.append("  - id: %d" % c["id"])
        lines.append("    name: %s" % c["name"])
        lines.append("    parent_id: %d" % c["parent_id"])
        lines.append("    sort: %d" % c["sort"])
    lines.append("phrases:")
    for p in phrases:
        lines.append("  - id: %d" % p["id"])
        lines.append("    content: %s" % p["content"])
        lines.append("    code: %s" % (('"%s"' % p["code"]) if p["code"] else '""'))
        lines.append("    category_id: %d" % p["category_id"])
        lines.append("    sort: %d" % p["sort"])
        lines.append("    create_time: %d" % p["create_time"])
        lines.append("    update_time: %d" % p["update_time"])
    text = "\n".join(lines) + "\n"
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


def run(args):
    p = subprocess.run([EXE] + args, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    return p.returncode


def cat_key(c):
    return (c.get("name"), c.get("parent_id"))


def main():
    for d in (SRC_DIR, EMPTY_DIR, MERGE_DIR):
        os.makedirs(d, exist_ok=True)

    src_cats = [
        {"id": 1, "name": "合成夹具-问候", "parent_id": 0, "sort": 1},
        {"id": 2, "name": "合成夹具-客户", "parent_id": 1, "sort": 2},
        {"id": 3, "name": "合成夹具-售后", "parent_id": 0, "sort": 3},
    ]
    src_phrases = [
        {"id": 1, "content": "合成夹具问候甲", "code": "JJ-A", "category_id": 1, "sort": 1,
         "create_time": 1767225845, "update_time": 1767225845},
        {"id": 2, "content": "合成夹具客户乙", "code": "KH-B", "category_id": 2, "sort": 2,
         "create_time": 1767225846, "update_time": 1767225900},
        {"id": 3, "content": "合成夹具售后丙", "code": "", "category_id": 3, "sort": 3,
         "create_time": 1767225847, "update_time": 1767225847},
        {"id": 4, "content": "合成夹具问候丁", "code": "JJ-D", "category_id": 1, "sort": 4,
         "create_time": 1767225848, "update_time": 1767225848},
        {"id": 5, "content": "合成夹具无分类戊", "code": "WL-E", "category_id": 0, "sort": 5,
         "create_time": 1767225849, "update_time": 1767225849},
    ]
    src_lib = os.path.join(SRC_DIR, "phrases.yaml")
    write_native_yaml(src_lib, src_cats, src_phrases, 6)
    src_before = open(src_lib, "rb").read()

    merge_cats = [{"id": 1, "name": "合成夹具-问候", "parent_id": 0, "sort": 1}]
    merge_phrases = [{"id": 1, "content": "合成夹具问候甲", "code": "JJ-A", "category_id": 1,
                      "sort": 1, "create_time": 1767225845, "update_time": 1767225845}]
    write_native_yaml(os.path.join(MERGE_DIR, "phrases.yaml"), merge_cats, merge_phrases, 2)

    # ---- 停掉在跑的实例：headless 导入要抢单实例互斥体 ----
    subprocess.run(["taskkill", "/IM", "FluxPhrase.exe", "/F"], stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL)
    time.sleep(0.6)

    # ================= T1 导出 =================
    for f in (A_YAML, B_YAML, C_YAML):
        if os.path.exists(f):
            os.remove(f)
    before = open(src_lib, "rb").read()
    rc = run(["--data-dir", SRC_DIR, "--export", A_YAML])
    rec("T1 导出退出码 0", rc == 0, "rc=%d" % rc)
    rec("T1 导出文件已生成", os.path.exists(A_YAML))
    after = open(src_lib, "rb").read()
    rec("T1 导出只读，未改动源库文件", before == after)

    # ================= T2 导出内容 =================
    if os.path.exists(A_YAML):
        raw = open(A_YAML, "rb").read()
        rec("T2 导出文件无 BOM", not raw.startswith(b"\xef\xbb\xbf"))
        rec("T2 导出文件以换行结尾", raw.endswith(b"\n"))
        a = parse_yaml(A_YAML)
        rec("T2 format 标记正确", a.get("format") == "fluxphrase-library", repr(a.get("format")))
        rec("T2 version=1", a.get("version") == 1)
        rec("T2 分类数 3", len(a.get("categories", [])) == 3, str(len(a.get("categories", []))))
        rec("T2 短语数 5", len(a.get("phrases", [])) == 5, str(len(a.get("phrases", []))))
        a_cats = {c["name"]: c for c in a.get("categories", [])}
        rec("T2 分类字段逐项一致", all(
            a_cats.get(c["name"], {}).get("id") == c["id"] and
            a_cats.get(c["name"], {}).get("parent_id") == c["parent_id"] and
            a_cats.get(c["name"], {}).get("sort") == c["sort"] for c in src_cats))
        a_ph = {p["content"]: p for p in a.get("phrases", [])}
        rec("T2 短语字段逐项一致（含 code / sort / 时间戳）", all(
            a_ph.get(p["content"], {}).get("id") == p["id"] and
            a_ph.get(p["content"], {}).get("code") == p["code"] and
            a_ph.get(p["content"], {}).get("category_id") == p["category_id"] and
            a_ph.get(p["content"], {}).get("sort") == p["sort"] and
            a_ph.get(p["content"], {}).get("create_time") == p["create_time"] and
            a_ph.get(p["content"], {}).get("update_time") == p["update_time"] for p in src_phrases))
    else:
        rec("T2 导出内容检查", False, "导出文件缺失")

    # ================= T3 空库导入（原样恢复） =================
    empty_lib = os.path.join(EMPTY_DIR, "phrases.yaml")
    if os.path.exists(empty_lib):
        os.remove(empty_lib)
    rc = run(["--data-dir", EMPTY_DIR, "--import", A_YAML])
    rec("T3 空库导入退出码 0", rc == 0, "rc=%d" % rc)
    rec("T3 导入后库文件已生成", os.path.exists(empty_lib))
    if os.path.exists(empty_lib):
        e = parse_yaml(empty_lib)
        e_cats = {c["name"]: c for c in e.get("categories", [])}
        rec("T3 空库导入后分类 id/层级/排序原样保留", all(
            e_cats.get(c["name"], {}).get("id") == c["id"] and
            e_cats.get(c["name"], {}).get("parent_id") == c["parent_id"] and
            e_cats.get(c["name"], {}).get("sort") == c["sort"] for c in src_cats))
        e_ph = {p["content"]: p for p in e.get("phrases", [])}
        rec("T3 空库导入后短语 id/code/排序/时间戳原样保留", all(
            e_ph.get(p["content"], {}).get("id") == p["id"] and
            e_ph.get(p["content"], {}).get("code") == p["code"] and
            e_ph.get(p["content"], {}).get("category_id") == p["category_id"] and
            e_ph.get(p["content"], {}).get("sort") == p["sort"] and
            e_ph.get(p["content"], {}).get("create_time") == p["create_time"] and
            e_ph.get(p["content"], {}).get("update_time") == p["update_time"] for p in src_phrases))

        # ================= T4 导出→导入→再导出 逐字段一致 =================
        rc = run(["--data-dir", EMPTY_DIR, "--export", B_YAML])
        rec("T4 导入后再次导出退出码 0", rc == 0, "rc=%d" % rc)
        if os.path.exists(B_YAML):
            b = parse_yaml(B_YAML)
            rec("T4 往返后分类集合一致", [c["name"] for c in b.get("categories", [])] ==
                [c["name"] for c in a.get("categories", [])])
            rec("T4 往返后短语集合一致", [p["content"] for p in b.get("phrases", [])] ==
                [p["content"] for p in a.get("phrases", [])])
            rec("T4 往返后逐字段一致", b.get("categories") == a.get("categories") and
                b.get("phrases") == a.get("phrases"),
                "next_id %s vs %s" % (b.get("next_id"), a.get("next_id")))

    # ================= T5 合并（非空库，既有数据不删） =================
    merge_lib = os.path.join(MERGE_DIR, "phrases.yaml")
    before_merge = open(merge_lib, "rb").read()
    rc = run(["--data-dir", MERGE_DIR, "--import", A_YAML])
    rec("T5 非空库导入退出码 0", rc == 0, "rc=%d" % rc)
    rec("T5 旧库已备份", len([f for f in os.listdir(MERGE_DIR) if f.startswith("phrases")]) >= 2,
        ",".join(sorted(os.listdir(MERGE_DIR))))
    rc = run(["--data-dir", MERGE_DIR, "--export", C_YAML])
    rec("T5 合并后导出退出码 0", rc == 0, "rc=%d" % rc)
    if os.path.exists(C_YAML):
        c = parse_yaml(C_YAML)
        c_cats = {x["name"]: x for x in c.get("categories", [])}
        c_ph = {x["content"]: x for x in c.get("phrases", [])}
        rec("T5 原分类被复用（未新建同名分类）", "合成夹具-问候" in c_cats and
            c_cats["合成夹具-问候"]["id"] == 1)
        rec("T5 新增分类 2 个（客户 / 售后）", "合成夹具-客户" in c_cats and "合成夹具-售后" in c_cats,
            "分类数=%d" % len(c.get("categories", [])))
        rec("T5 子分类层级保留（客户的父 = 问候）",
            c_cats.get("合成夹具-客户", {}).get("parent_id") == c_cats["合成夹具-问候"]["id"])
        rec("T5 原有短语仍在且 id/code/sort 未变",
            c_ph.get("合成夹具问候甲", {}).get("id") == 1 and
            c_ph.get("合成夹具问候甲", {}).get("code") == "JJ-A" and
            c_ph.get("合成夹具问候甲", {}).get("sort") == 1)
        rec("T5 重复内容未重复导入",
            sum(1 for x in c.get("phrases", []) if x["content"] == "合成夹具问候甲") == 1)
        rec("T5 5 条源短语全部落地",
            all(p["content"] in c_ph for p in src_phrases),
            "短语数=%d" % len(c.get("phrases", [])))
        rec("T5 新短语编码与时间戳照搬",
            all(c_ph[p["content"]]["code"] == p["code"] and
                c_ph[p["content"]]["create_time"] == p["create_time"] and
                c_ph[p["content"]]["update_time"] == p["update_time"] for p in src_phrases))
        rec("T5 无分类短语保留在默认分类",
            c_ph.get("合成夹具无分类戊", {}).get("category_id") == 0)
        rec("T5 追加到已有分类的新短语排在原条目之后",
            c_ph.get("合成夹具问候丁", {}).get("sort", 0) > c_ph.get("合成夹具问候甲", {}).get("sort", 0),
            "丁 sort=%s 甲 sort=%s" % (c_ph.get("合成夹具问候丁", {}).get("sort"),
                                       c_ph.get("合成夹具问候甲", {}).get("sort")))
        rec("T5 新建空分类沿用源排序号",
            c_cats.get("合成夹具-客户", {}).get("sort") == 2,
            "客户 sort=%s" % c_cats.get("合成夹具-客户", {}).get("sort"))
        rec("T5 源库文件在整个过程中未被改动", src_before == open(src_lib, "rb").read())
        rec("T5 目标库确实被写入（合并结果落盘）", before_merge != open(merge_lib, "rb").read())

    # ================= T6 负向：导出写回自己的库文件 =================
    rc = run(["--data-dir", SRC_DIR, "--export", src_lib])
    rec("T6 拒绝把导出副本写回正在用的库文件", rc == 7, "rc=%d" % rc)

    # ================= T7 负向：外来格式文件 =================
    foreign = os.path.join(WORK, "foreign.yaml")
    with open(foreign, "w", encoding="utf-8", newline="\n") as f:
        f.write("format: some-other-tool\nversion: 1\ncategories: []\nphrases: []\n")
    rc = run(["--data-dir", EMPTY_DIR, "--import", foreign])
    rec("T7 拒绝导入 format 标记不符的文件", rc == 6, "rc=%d" % rc)

    # ================= T8 负向：损坏文件 =================
    broken = os.path.join(WORK, "broken.yaml")
    with open(broken, "w", encoding="utf-8", newline="\n") as f:
        f.write("version: 1\ncategories: [\n")
    rc = run(["--data-dir", EMPTY_DIR, "--import", broken])
    rec("T8 拒绝导入损坏文件", rc == 6, "rc=%d" % rc)

    # ================= T9 负向：库缺失时导出 =================
    missing_dir = os.path.join(WORK, "missing-lib")
    os.makedirs(missing_dir, exist_ok=True)
    rc = run(["--data-dir", missing_dir, "--export", os.path.join(WORK, "x.yaml")])
    rec("T9 库缺失时导出报错退出码 4", rc == 4, "rc=%d" % rc)

    # ================= 汇总报告 =================
    ok = sum(1 for _, o, _ in RESULTS if o)
    total = len(RESULTS)
    lines = []
    lines.append("# FluxPhrase 1.4.0 导入/导出 真机验收（合成夹具）")
    lines.append("")
    lines.append("- 生成时间：%s" % time.strftime("%Y-%m-%d %H:%M:%S"))
    lines.append("- 被测 exe：`build\\Release\\FluxPhrase.exe`（1.4.0）")
    lines.append("- 夹具目录：`reports\\fixture-1.4.0\\`（合成数据，不含任何真机内容）")
    lines.append("- 结论：**%d / %d 通过**" % (ok, total))
    lines.append("")
    lines.append("## 检查项")
    lines.append("")
    lines.append("| # | 检查项 | 结果 | 说明 |")
    lines.append("| --- | --- | --- | --- |")
    for i, (name, o, detail) in enumerate(RESULTS, 1):
        lines.append("| %d | %s | %s | %s |" % (i, name, "通过" if o else "**失败**",
                                              detail.replace("|", "/")))
    lines.append("")
    lines.append("## 未覆盖")
    lines.append("")
    lines.append("- 图形界面里的导入/导出对话框与右键菜单（需人工点验，未在本脚本覆盖）")
    lines.append("- 已有实例在跑时 headless 导入应退 5（互斥体行为由单测 `tray_second_acquire_fails_while_first_holds` 覆盖）")
    lines.append("- 真机 `phrases.yaml` 未被本脚本触碰（合成夹具隔离）")
    lines.append("")
    with open(REPORT, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print("\n== %d/%d passed ==  report: %s" % (ok, total, REPORT))
    return 0 if ok == total else 1


if __name__ == "__main__":
    sys.exit(main())
