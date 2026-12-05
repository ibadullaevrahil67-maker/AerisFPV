import json,os,pathlib,subprocess,sys
exe=pathlib.Path(sys.argv[1]).resolve();root=pathlib.Path(sys.argv[2]).resolve()
env=dict(os.environ);env.pop('LOCALAPPDATA',None)
explicit=subprocess.run([str(exe),'--probe','1','--no-connect','--root',str(root)],env=env,capture_output=True,text=True,timeout=15)
assert explicit.returncode==0,(explicit.returncode,explicit.stderr)
report=json.loads((root/'last-check.json').read_text(encoding='utf-8'))
assert report['probe_only'] and report['state']=='connection_disabled',report
missing=subprocess.run([str(exe),'--probe','1','--no-connect'],env=env,capture_output=True,text=True,timeout=15)
assert missing.returncode==1 and 'LOCALAPPDATA unavailable' in missing.stderr,(missing.returncode,missing.stderr)
help_check=subprocess.run([str(exe),'--help'],env=env,capture_output=True,text=True,timeout=15)
assert help_check.returncode==0 and 'AerisFPV' in help_check.stdout,(help_check.returncode,help_check.stderr)
print('3 missing-environment startup checks passed; isolated roots, no game access')
