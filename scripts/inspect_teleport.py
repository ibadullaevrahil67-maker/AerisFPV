"""Bounded read-only reflection/point audit for the exact installed FPV build."""
import argparse, hashlib, json, pathlib, struct
from read_only_process import Reader

cli=argparse.ArgumentParser()
cli.add_argument("--pid",required=True,type=int)
cli.add_argument("--out",required=True,type=pathlib.Path)
cli.add_argument("--server-movement",action="store_true",help="Read reflected soldier/controller movement RPC metadata; never invoke functions")
args=cli.parse_args()
profile=json.loads((pathlib.Path(__file__).resolve().parents[1]/"profiles/23452483.json").read_text(encoding="utf8"))
r=Reader(args.pid)
try:
    digest=hashlib.sha256(pathlib.Path(r.modules[0][1]).read_bytes()).hexdigest()
    if digest!=profile["sha256"]:raise RuntimeError("EXE hash mismatch")
    pool=r.base+profile["name_pool_rva"];arr=r.base+profile["object_array_rva"]
    blocks={};names={};objects={}
    def name(value):
        if value in names:return names[value]
        block=value>>16;offset=(value&65535)*2
        if block>r.val(pool+8,"I"):return ""
        if block not in blocks:blocks[block]=r.read(r.val(pool+16+block*8),131072)
        b=blocks[block]
        if offset+2>len(b):return ""
        h=struct.unpack_from("<H",b,offset)[0];n=h>>6
        if not 0<n<1024:return ""
        result=b[offset+2:offset+2+n*(2 if h&1 else 1)].decode("utf-16le" if h&1 else "utf8",errors="replace")
        names[value]=result;return result
    count=r.val(arr+20,"i");chunks=r.val(arr)
    if not 0<count<2000000:raise RuntimeError("invalid object count")
    for start in range(0,count,65536):
        data=r.read(r.val(chunks+(start//65536)*8),min(65536,count-start)*24)
        for i in range(len(data)//24):
            address=struct.unpack_from("<Q",data,i*24)[0];header=r.read(address,40)
            if len(header)!=40:continue
            vt,flags,index,cls,n,number,outer=struct.unpack("<QIiQIIQ",header)
            if index==start+i and not flags&0x18000:objects[address]={"name":name(n),"class":cls,"outer":outer,"flags":flags}
    def objname(address):return objects.get(address,{}).get("name","")
    def fields(address):
        result=[];field=r.val(address+0x50);seen=set()
        while field and field not in seen and len(seen)<1024:
            seen.add(field);kind=r.val(field+8)
            result.append({"name":name(r.val(field+0x20,"I")),"kind":name(r.val(kind,"I")),
                           "offset":r.val(field+0x44,"i"),"size":r.val(field+0x34,"i")})
            field=r.val(field+0x18)
        return result
    result={"pid":args.pid,"exe_sha256":digest,"objects":len(objects),"functions":[],"classes":[],"points":[]}
    if args.server_movement:
        result["server_movement_functions"]=[]
        result["soldier_root_transform_scripts"]=[]
        result["smoothsync_owner_classes"]={}
        result["audit_scope"]="Reflected functions of Pawn/Controller/MovementComponent descendants and SmoothSync; metadata only, not a proof of server permissions or exhaustive native code coverage"
        def movement_class(address):
            seen=set()
            while address and address not in seen and len(seen)<64:
                seen.add(address)
                if objname(address) in ("Pawn","Controller","MovementComponent","SmoothSync"):return True
                address=r.val(address+0x40)
            return False
    for address,o in objects.items():
        cls=objname(o["class"]);n=o["name"]
        if args.server_movement and cls=="SmoothSync" and not o["flags"]&0x30:
            owner=objects.get(o["outer"],{})
            owner_class=objname(owner.get("class",0)) or "unavailable"
            counts=result["smoothsync_owner_classes"]
            counts[owner_class]=counts.get(owner_class,0)+1
        if args.server_movement and cls=="Function" and objname(o["outer"])=="BP_Character_Base_C" and n in (
            "ServerSetRootTransform","ServerEndRagdoll","ServerStartFallen","ExecuteUbergraph_BP_Character_Base"):
            length=r.val(address+0x68,"i");capacity=r.val(address+0x6c,"i")
            script=r.read(r.val(address+0x60),length) if 0<length<=capacity<=1048576 else b""
            references=[]
            if script:
                for target,desc in objects.items():
                    if objname(desc["class"])!="Function":continue
                    offset=script.find(struct.pack("<Q",target))
                    if offset>=0:references.append({"function":objname(desc["outer"])+"."+desc["name"],"byte_offset":offset})
            result["soldier_root_transform_scripts"].append({"function":n,"script_bytes":len(script),"fields":fields(address),
                "embedded_function_references":references,"reference_limit":"Raw validated UFunction pointer matches in script bytes; not a full bytecode control-flow proof"})
        if args.server_movement and cls=="Function" and movement_class(o["outer"]):
            flags=r.val(address+0xb0,"I")
            if flags&0x00200040==0x00200040:
                result["server_movement_functions"].append({"name":n,"owner":objname(o["outer"]),"flags":hex(flags),
                    "parms":r.val(address+0xb4,"B"),"size":r.val(address+0xb6,"H"),"fields":fields(address)})
        if cls=="Function" and ((objname(o["outer"])=="Actor" and n in ("K2_TeleportTo","K2_GetActorRotation")) or (objname(o["outer"])=="Character" and n in ("ClientAdjustPosition","ClientVeryShortAdjustPosition","ClientMoveResponsePacked"))):
            result["functions"].append({"name":n,"owner":objname(o["outer"]),"flags":hex(r.val(address+0xb0,"I")),"parms":r.val(address+0xb4,"B"),"size":r.val(address+0xb6,"H"),
                                       "native_rva":hex(r.val(address+0xd8)-r.base),"fields":fields(address)})
        if cls in ("Class","BlueprintGeneratedClass") and n in ("BP_ControlPointVolume_C","BP_ConquestGameState_C","BP_Character_Base_C","PlayerState"):
            result["classes"].append({"name":n,"size":r.val(address+0x58,"I"),"fields":fields(address)})
        if cls=="BP_ControlPointVolume_C" and not o["flags"]&0x30:
            t=profile["types"]["BP_ControlPointVolume_C"]["fields"]
            root=r.val(address+profile["types"]["Actor"]["fields"]["RootComponent"]["offset"])
            position=r.read(root+0x200,24)
            text=r.val(address+t["Name"]["offset"]);string=text+profile["teleport"]["literal_text_string_offset"]
            data=r.val(string);length=r.val(string+8,"i");capacity=r.val(string+12,"i")
            label=r.read(data,length*2).decode("utf-16le",errors="replace").rstrip("\0") if 1<=length<=2 and length<=capacity<128 else ""
            result["points"].append({"index":r.val(address+t["Index"]["offset"],"i"),"label":label,
                                     "position_cm":struct.unpack("<ddd",position) if len(position)==24 else None})
    args.out.parent.mkdir(parents=True,exist_ok=True)
    args.out.write_text(json.dumps(result,indent=2)+"\n",encoding="utf8")
    if args.server_movement:
        print(json.dumps({"output":str(args.out),"objects":len(objects),"server_movement_functions":len(result["server_movement_functions"]),
            "teleport_named_server_candidates":[f["owner"]+"."+f["name"] for f in result["server_movement_functions"] if "teleport" in f["name"].lower()]},indent=2))
    else:
        print(json.dumps({"output":str(args.out),"functions":result["functions"],"points":result["points"]},indent=2))
finally:r.close()
