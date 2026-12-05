"""Read local UE XML/minidumps; emit a bounded summary, never copy memory dumps."""
import argparse, datetime, hashlib, json, pathlib, struct, xml.etree.ElementTree as ET

def inspect(directory):
    xml = ET.parse(directory / "CrashContext.runtime-xml").getroot()
    rp = xml.find("RuntimeProperties")
    result = {k: rp.findtext(k) for k in
              ("CrashGUID", "ProcessId", "SecondsSinceStart", "ErrorMessage", "EngineVersion", "PCallStack")}
    result["context_sha256"] = hashlib.sha256((directory / "CrashContext.runtime-xml").read_bytes()).hexdigest()
    result["folder_mtime_utc"] = datetime.datetime.fromtimestamp(directory.stat().st_mtime,datetime.timezone.utc).isoformat()
    dump = directory / "UEMinidump.dmp"
    b = dump.read_bytes()
    result["dump_sha256"] = hashlib.sha256(b).hexdigest()
    result["dump_size"] = len(b)
    count, table = struct.unpack_from("<II", b, 8)
    modules = []
    for i in range(count):
        kind, size, rva = struct.unpack_from("<III", b, table + i*12)
        if kind == 4:
            for j in range(struct.unpack_from("<I", b, rva)[0]):
                base, length, checksum, timestamp, name = struct.unpack_from("<QIIII", b, rva+4+j*108)
                n = struct.unpack_from("<I", b, name)[0]
                path = b[name+4:name+4+n].decode("utf-16le",errors="replace")
                modules.append({"name":pathlib.PureWindowsPath(path).name,"base":base,"size":length,"timestamp":timestamp})
        if kind == 6:
            code = struct.unpack_from("<I",b,rva+8)[0]
            address = struct.unpack_from("<Q",b,rva+24)[0]
            access, fault = struct.unpack_from("<QQ",b,rva+40)
            context_size, context = struct.unpack_from("<II",b,rva+160)
            result["exception"]={"code":hex(code),"instruction_address":hex(address),"access_kind":access,"fault_address":hex(fault),
                "registers":{name:hex(struct.unpack_from("<Q",b,context+off)[0]) for name,off in
                             (("rax",120),("rcx",128),("rdx",136),("rbx",144),("rsp",152),("rsi",168),("rdi",176),("rip",248))}}
    address = int(result["exception"]["instruction_address"],16)
    result["fault_module"] = next(({"name":m["name"],"rva":hex(address-m["base"])} for m in modules
                                   if m["base"]<=address<m["base"]+m["size"]),None)
    result["instrumentation_named_modules"]=[m["name"] for m in modules if any(x in m["name"].lower() for x in ("frida","gum","aeris"))]
    result["module_count"]=len(modules)
    result["limitations"]=["A faulting module/stack identifies the crash site, not necessarily the root cause.",
                          "No named instrumentation module does not exclude injected/manual-mapped code.",
                          "Raw dumps and private process memory are not included in this report."]
    return result

if __name__ == "__main__":
    cli=argparse.ArgumentParser()
    cli.add_argument("--root",type=pathlib.Path,required=True)
    cli.add_argument("--out",type=pathlib.Path,required=True)
    cli.add_argument("--limit",type=int,default=4)
    args=cli.parse_args()
    directories=sorted((p for p in args.root.iterdir() if p.is_dir() and (p/"UEMinidump.dmp").exists()),
                       key=lambda p:p.stat().st_mtime,reverse=True)[:max(1,min(20,args.limit))]
    report=[inspect(p) for p in directories]
    args.out.parent.mkdir(parents=True,exist_ok=True)
    args.out.write_text(json.dumps(report,indent=2)+"\n",encoding="utf8")
    print(json.dumps([{"pid":x["ProcessId"],"utc":x["folder_mtime_utc"],"fault":x["fault_module"],
                       "access":x["ErrorMessage"]} for x in report],indent=2))
