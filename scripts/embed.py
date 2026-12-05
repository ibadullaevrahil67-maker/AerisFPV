import pathlib,sys
root=pathlib.Path(sys.argv[1]);dest=pathlib.Path(sys.argv[2]);dest.parent.mkdir(parents=True,exist_ok=True)
def write_changed(path, content):
 if not path.exists() or path.read_text(encoding='utf8') != content:
  path.write_text(content,encoding='utf8')
parts=['#pragma once\n#include <string>\n']
for name,path in [('profile','profiles/23452483.json'),('agent','agent/runtime.js'),('guidance','agent/drone_guidance.js'),('guidance_checks','tests/drone_native_checks.js'),('visuals','aeris/menu-visual-defaults.json'),('licenses','licenses/catalog.json')]:
 output=parts if name!='licenses' else ['#pragma once\n#include <string>\n']
 data=(root/path).read_bytes()
 if name=='guidance_checks':data=(root/'tests/drone_agility_checks.js').read_bytes()+b'\n'+(root/'tests/drone_recovery_checks.js').read_bytes()+b'\n'+(root/'tests/drone_attack_checks.js').read_bytes()+b'\n'+data+b'\nconst nativeRecoveryReports=droneRecoveryChecks(DroneGuidance,nativeAssert);\nconst nativeAttackReports=droneAttackChecks(DroneGuidance,nativeAssert);\nconst nativeAgilityReports=droneAgilityChecks(DroneGuidance,nativeAssert);\n'
 if name=='agent':data=b'const Echo={};\n'+(root/'aeris/agent/03_math.js').read_bytes()+b'\n'+(root/'agent/drone_guidance.js').read_bytes()+b'\n'+data
 output.append('inline constexpr unsigned char '+name+'_bytes[] = {\n')
 for i in range(0,len(data),32):output.append(','.join(str(x) for x in data[i:i+32])+',\n')
 output.append('};\ninline const std::string embedded_'+name+'{reinterpret_cast<const char*>('+name+'_bytes),sizeof('+name+'_bytes)};\n')
 if name=='licenses':write_changed(dest.parent/'licenses_data.h',''.join(output))
write_changed(dest,''.join(parts))
