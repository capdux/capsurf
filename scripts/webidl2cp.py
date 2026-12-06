#!/usr/bin/env python3
"""
WebIDL -> QuickJS-CP Code Generator (scripts/webidl2cp.py)
Generates QuickJS-CP bindings (ClassID, brand descriptors, WebIDL arg validation,
prototype/inheritance wiring) from .webidl files in src/js/idl/.
"""

import os
import re
import sys
from pathlib import Path


def strip_comments(text: str) -> str:
    text = re.sub(r"//[^\n]*", "", text)
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return text


def parse_args(raw: str):
    args = []
    if not raw.strip():
        return args
    depth = 0
    cur = []
    for ch in raw:
        if ch in "(<[{":
            depth += 1
        elif ch in ")>]}":
            depth -= 1
        if ch == "," and depth == 0:
            args.append("".join(cur).strip())
            cur = []
        else:
            cur.append(ch)
    if cur:
        args.append("".join(cur).strip())

    parsed = []
    for a in args:
        if not a:
            continue
        optional = False
        if a.startswith("optional "):
            optional = True
            a = a[len("optional ") :].strip()
        default = None
        if "=" in a:
            a, default = a.split("=", 1)
            a = a.strip()
            default = default.strip()
        parts = a.rsplit(" ", 1)
        if len(parts) == 2:
            ty, name = parts[0].strip(), parts[1].strip()
        else:
            ty, name = "any", parts[0].strip()
        parsed.append({"type": ty, "name": name, "optional": optional, "default": default})
    return parsed


def parse_webidl(text: str):
    text = strip_comments(text)
    interfaces = []
    dictionaries = {}

    for m in re.finditer(r"dictionary\s+(\w+)(?:\s*:\s*(\w+))?\s*\{(.*?)\}\s*;", text, flags=re.S):
        name, parent, body = m.group(1), m.group(2), m.group(3)
        fields = []
        for line in body.split(";"):
            line = line.strip()
            if not line:
                continue
            req = False
            if line.startswith("required "):
                req = True
                line = line[len("required ") :].strip()
            default = None
            if "=" in line:
                line, default = line.split("=", 1)
                line = line.strip()
                default = default.strip()
            parts = line.rsplit(" ", 1)
            if len(parts) == 2:
                fields.append({"type": parts[0].strip(), "name": parts[1].strip(), "required": req, "default": default})
        dictionaries[name] = {"name": name, "parent": parent, "fields": fields}

    for m in re.finditer(r"interface\s+(\w+)(?:\s*:\s*(\w+))?\s*\{(.*?)\}\s*;", text, flags=re.S):
        name, parent, body = m.group(1), m.group(2), m.group(3)
        ctor = None
        attrs = []
        methods = []
        consts = []
        for stmt in body.split(";"):
            stmt = stmt.strip()
            if not stmt:
                continue
            ext_str = ""
            ext_m = re.match(r"^\[([^\]]+)\]\s*(.*)$", stmt, flags=re.S)
            if ext_m:
                ext_str = ext_m.group(1)
                stmt = ext_m.group(2).strip()
            if not stmt:
                continue
            cm = re.match(r"constructor\s*\((.*)\)$", stmt, flags=re.S)
            if cm:
                ctor = parse_args(cm.group(1))
                continue
            km = re.match(r"const\s+.+?\s+(\w+)\s*=\s*(-?\d+)$", stmt)
            if km:
                consts.append({"name": km.group(1), "value": int(km.group(2))})
                continue
            am = re.match(r"(readonly\s+)?attribute\s+(.+?)\s+(\w+)$", stmt)
            if am:
                reflect = None
                if "Reflect" in ext_str:
                    rm = re.search(r'Reflect(?:="([^"]*)")?', ext_str)
                    dm = re.search(r'ReflectDefault=(-?\d+)', ext_str)
                    attr_name = rm.group(1) if (rm and rm.group(1)) else am.group(3).lower()
                    ty = am.group(2).strip()
                    if ty == "boolean":
                        kind = "bool"
                    elif ty in ("long", "short"):
                        kind = "int"
                    elif ty in ("unsigned long", "unsigned short"):
                        kind = "uint"
                    else:
                        kind = "str"
                    reflect = {
                        "kind": kind,
                        "attr": attr_name,
                        "default": int(dm.group(1)) if dm else (1 if attr_name == "start" else 0),
                    }
                attrs.append({"readonly": bool(am.group(1)), "type": am.group(2).strip(), "name": am.group(3), "reflect": reflect})
                continue
            mm = re.match(r"(.+?)\s+(\w+)\s*\((.*)\)$", stmt, flags=re.S)
            if mm:
                methods.append({
                    "ret": mm.group(1).strip(),
                    "name": mm.group(2).strip(),
                    "args": parse_args(mm.group(3)),
                })
        interfaces.append({
            "name": name,
            "parent": parent,
            "ctor": ctor,
            "attrs": attrs,
            "methods": methods,
            "consts": consts,
        })
    return interfaces, dictionaries


def emit_cp(module_name: str, interfaces):
    has_reflect = any(a.get("reflect") is not None for iface in interfaces for a in iface["attrs"])
    has_consts = any(iface.get("consts") for iface in interfaces)
    lines = [
        f"// AUTO-GENERATED by scripts/webidl2cp.py from src/js/idl/{module_name}.webidl",
        "// DO NOT EDIT MANUALLY.",
        "",
        "import {",
        "    JSRuntime,",
        "    JSContext,",
        "    JSClassDef,",
        "    JSValue,",
        "    JS_NewClassID,",
        "    JS_NewClass,",
        "    JS_NewObject,",
        "    JS_NewObjectClass,",
        "    JS_NewCFunction2,",
        "    JS_SetClassProto,",
        "    JS_SetPrototype,",
        "    JS_SetConstructor,",
        "    JS_GetGlobalObject,",
        "    JS_GetPropertyStr,",
        "    JS_DefinePropertyValueStr,",
        "    JS_FreeValue,",
        "    JS_DupValue,",
        "    JS_PROP_C_W_E,",
        "    jsUndefined,",
        "    jsNull,",
        "    jsException,",
        "    jsIsUndefined,",
        "} from \"../qjs_engine.cp\";",
        "import {",
        "    webidlRegisterDescriptor,",
        "    webidlCheckBrand,",
        "    webidlRequireArgc,",
        "    webidlThrowTypeError,",
        "    webidlDefineMethod,",
        "    webidlDefineGetterSetter,",
        "    webidlDefineToStringTag,",
        *(["    webidlDefineConstant,"] if has_consts else []),
        "} from \"../webidl_runtime.cp\";",
        *(
            [
                "import {",
                "    htmlReflectGetStr,",
                "    htmlReflectSetStr,",
                "    htmlReflectGetBool,",
                "    htmlReflectSetBool,",
                "    htmlReflectGetInt,",
                "    htmlReflectSetInt,",
                "    htmlReflectGetUInt,",
                "    htmlReflectSetUInt,",
                "} from \"../impl/html_reflect_impl.cp\";",
            ]
            if has_reflect
            else []
        ),
        "",
    ]

    local_names = {iface["name"] for iface in interfaces}
    for iface in interfaces:
        n = iface["name"]
        lines.append(f"pub let g_{n.lower()}_class_id: u32 = 0;")
    lines.append("")

    for iface in interfaces:
        n = iface["name"]
        nl = n.lower()
        parent = iface["parent"]
        parent_cid = f"g_{parent.lower()}_class_id" if (parent and parent in local_names) else "0"

        for attr in iface["attrs"]:
            an = attr["name"]
            ref = attr.get("reflect")
            if ref is not None:
                kind = ref["kind"]
                rattr = ref["attr"]
                rdef = ref["default"]
                lines.append(f"@c fn qjs_{nl}_get_{an}(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {{")
                lines.append("    * = argc; * = argv;")
                if kind == "str":
                    lines.append(f"    return htmlReflectGetStr(ctx, this_val, \"{rattr}\");")
                elif kind == "bool":
                    lines.append(f"    return htmlReflectGetBool(ctx, this_val, \"{rattr}\");")
                elif kind == "int":
                    lines.append(f"    return htmlReflectGetInt(ctx, this_val, \"{rattr}\", {rdef});")
                else:
                    lines.append(f"    return htmlReflectGetUInt(ctx, this_val, \"{rattr}\", {rdef});")
                lines.append("}")
                lines.append("")
                if not attr["readonly"]:
                    lines.append(f"@c fn qjs_{nl}_set_{an}(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {{")
                    lines.append(f"    if (!webidlRequireArgc(ctx, argc, 1, \"{n}\", \"set {an}\")) return jsException();")
                    if kind == "str":
                        lines.append(f"    return htmlReflectSetStr(ctx, this_val, \"{rattr}\", unsafe {{ argv[0] }});")
                    elif kind == "bool":
                        lines.append(f"    return htmlReflectSetBool(ctx, this_val, \"{rattr}\", unsafe {{ argv[0] }});")
                    elif kind == "int":
                        lines.append(f"    return htmlReflectSetInt(ctx, this_val, \"{rattr}\", unsafe {{ argv[0] }});")
                    else:
                        lines.append(f"    return htmlReflectSetUInt(ctx, this_val, \"{rattr}\", unsafe {{ argv[0] }}, {rdef});")
                    lines.append("}")
                    lines.append("")
            else:
                lines.append(f"@c fn qjs_{nl}_get_{an}(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {{")
                lines.append("    * = argc;")
                lines.append("    * = argv;")
                lines.append(f"    const ptr = webidlCheckBrand(ctx, this_val, g_{nl}_class_id);")
                lines.append("    if (ptr == null) return jsException();")
                lines.append("    * = ptr;")
                lines.append("    return jsUndefined();")
                lines.append("}")
                lines.append("")
                if not attr["readonly"]:
                    lines.append(f"@c fn qjs_{nl}_set_{an}(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {{")
                    lines.append(f"    if (!webidlRequireArgc(ctx, argc, 1, \"{n}\", \"set {an}\")) return jsException();")
                    lines.append(f"    const ptr = webidlCheckBrand(ctx, this_val, g_{nl}_class_id);")
                    lines.append("    if (ptr == null) return jsException();")
                    lines.append("    * = ptr;")
                    lines.append("    * = argv;")
                    lines.append("    return jsUndefined();")
                    lines.append("}")
                    lines.append("")

        for m in iface["methods"]:
            mn = m["name"]
            min_argc = sum(1 for a in m["args"] if not a["optional"])
            lines.append(f"@c fn qjs_{nl}_{mn}(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {{")
            if min_argc > 0:
                lines.append(f"    if (!webidlRequireArgc(ctx, argc, {min_argc}, \"{n}\", \"{mn}\")) return jsException();")
            else:
                lines.append("    * = argc;")
            lines.append(f"    const ptr = webidlCheckBrand(ctx, this_val, g_{nl}_class_id);")
            lines.append("    if (ptr == null) return jsException();")
            lines.append("    * = ptr;")
            lines.append("    * = argv;")
            lines.append("    return jsUndefined();")
            lines.append("}")
            lines.append("")

        min_ctor_argc = sum(1 for a in iface["ctor"] if not a["optional"]) if iface["ctor"] is not None else 0
        lines.append(f"@c fn qjs_{nl}_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {{")
        if iface["ctor"] is None:
            lines.append("    * = new_target;")
            lines.append("    * = argc;")
            lines.append("    * = argv;")
            lines.append("    return webidlThrowTypeError(ctx, \"Illegal constructor\");")
        else:
            lines.append("    if (jsIsUndefined(new_target)) {")
            lines.append(f"        return webidlThrowTypeError(ctx, \"Failed to construct '{n}': Please use the 'new' operator.\");")
            lines.append("    }")
            if min_ctor_argc > 0:
                lines.append(f"    if (!webidlRequireArgc(ctx, argc, {min_ctor_argc}, \"{n}\", \"constructor\")) return jsException();")
            else:
                lines.append("    * = argc;")
            lines.append("    * = argv;")
            lines.append(f"    return JS_NewObjectClass(ctx, g_{nl}_class_id);")
        lines.append("}")
        lines.append("")

        lines.append(f"pub fn register_{nl}_idl(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {{")
        lines.append(f"    if (g_{nl}_class_id == 0) {{")
        lines.append(f"        * = JS_NewClassID(rt, &g_{nl}_class_id);")
        lines.append("    }")
        lines.append(f"    let class_def = JSClassDef {{ class_name: \"{n}\", finalizer: null, gc_mark: null, call_fn: null, exotic: null }};")
        lines.append(f"    * = JS_NewClass(rt, g_{nl}_class_id, &class_def);")
        lines.append(f"    webidlRegisterDescriptor(g_{nl}_class_id, {parent_cid}, \"{n}\");")
        lines.append("    const proto = JS_NewObject(ctx);")
        if parent:
            lines.append(f"    const p_ctor = unsafe {{ JS_GetPropertyStr(ctx, global_obj, \"{parent}\") }};")
            lines.append("    if (!jsIsUndefined(p_ctor)) {")
            lines.append("        const p_proto = unsafe { JS_GetPropertyStr(ctx, p_ctor, \"prototype\") };")
            lines.append("        if (!jsIsUndefined(p_proto)) {")
            lines.append("            * = JS_SetPrototype(ctx, proto, p_proto);")
            lines.append("        }")
            lines.append("        JS_FreeValue(ctx, p_proto);")
            lines.append("    }")
            lines.append("    JS_FreeValue(ctx, p_ctor);")
        for attr in iface["attrs"]:
            an = attr["name"]
            setter_arg = f"qjs_{nl}_set_{an}" if not attr["readonly"] else "null"
            lines.append(f"    webidlDefineGetterSetter(ctx, proto, \"{an}\", qjs_{nl}_get_{an}, {setter_arg});")
        for m in iface["methods"]:
            mn = m["name"]
            min_m = sum(1 for a in m["args"] if not a["optional"])
            lines.append(f"    webidlDefineMethod(ctx, proto, \"{mn}\", qjs_{nl}_{mn}, {min_m});")
        lines.append(f"    webidlDefineToStringTag(ctx, proto, \"{n}\");")
        lines.append(f"    JS_SetClassProto(ctx, g_{nl}_class_id, JS_DupValue(ctx, proto));")
        lines.append(f"    const ctor = unsafe {{ JS_NewCFunction2(ctx, qjs_{nl}_ctor, \"{n}\", {min_ctor_argc}, 2, 0) }};")
        for c in iface.get("consts", []):
            lines.append(f"    webidlDefineConstant(ctx, ctor, proto, \"{c['name']}\", {c['value']});")
        lines.append("    * = JS_SetConstructor(ctx, ctor, proto);")
        lines.append(f"    unsafe {{ * = JS_DefinePropertyValueStr(ctx, global_obj, \"{n}\", ctor, JS_PROP_C_W_E); }}")
        lines.append("    JS_FreeValue(ctx, proto);")
        lines.append("}")
        lines.append("")

    lines.append(f"pub fn register_{module_name}_all(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {{")
    for iface in interfaces:
        lines.append(f"    register_{iface['name'].lower()}_idl(ctx, rt, global_obj);")
    lines.append("}")
    return "\n".join(lines) + "\n"


def main():
    root = Path(__file__).resolve().parent.parent
    idl_dir = root / "src" / "js" / "idl"
    gen_dir = root / "src" / "js" / "gen"
    gen_dir.mkdir(parents=True, exist_ok=True)
    for idl_path in sorted(idl_dir.glob("*.webidl")):
        module_name = idl_path.stem
        interfaces, _ = parse_webidl(idl_path.read_text(encoding="utf-8"))
        out_path = gen_dir / f"{module_name}_idl.cp"
        out_path.write_text(emit_cp(module_name, interfaces), encoding="utf-8")
        print(f"Generated {out_path} ({len(interfaces)} interfaces)")


if __name__ == "__main__":
    main()
