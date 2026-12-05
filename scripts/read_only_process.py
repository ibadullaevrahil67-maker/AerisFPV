"""Read-only process research. Does not inject, invoke, or write game state."""
import ctypes as c, ctypes.wintypes as w, struct, json, pathlib, sys, time
k=c.WinDLL('kernel32',use_last_error=True)
k.OpenProcess.argtypes=[w.DWORD,w.BOOL,w.DWORD]; k.OpenProcess.restype=w.HANDLE
k.ReadProcessMemory.argtypes=[w.HANDLE,c.c_void_p,c.c_void_p,c.c_size_t,c.POINTER(c.c_size_t)];k.ReadProcessMemory.restype=w.BOOL
k.CloseHandle.argtypes=[w.HANDLE]
ps=c.WinDLL('psapi',use_last_error=True)
ps.EnumProcessModulesEx.argtypes=[w.HANDLE,c.c_void_p,w.DWORD,c.POINTER(w.DWORD),w.DWORD]
ps.GetModuleFileNameExW.argtypes=[w.HANDLE,w.HMODULE,w.LPWSTR,w.DWORD]
class Reader:
 def __init__(self,pid):
  self.h=k.OpenProcess(0x410,False,pid)
  if not self.h: raise OSError(c.get_last_error(),'OpenProcess read-only')
  mods=(w.HMODULE*2048)(); needed=w.DWORD()
  if not ps.EnumProcessModulesEx(self.h,mods,c.sizeof(mods),c.byref(needed),3):raise c.WinError(c.get_last_error())
  self.modules=[]
  for m in mods[:min(needed.value//c.sizeof(w.HMODULE),2048)]:
   s=c.create_unicode_buffer(32768);ps.GetModuleFileNameExW(self.h,m,s,len(s));self.modules.append((m,s.value))
  self.base=self.modules[0][0]
 def read(self,a,n):
  if a<0x10000 or n>0x1000000:return b''
  b=c.create_string_buffer(n); got=c.c_size_t()
  return b.raw if k.ReadProcessMemory(self.h,a,b,n,c.byref(got)) and got.value==n else b''
 def val(self,a,fmt='Q'):
  b=self.read(a,struct.calcsize(fmt));return struct.unpack(fmt,b)[0] if b else 0
 def close(self):k.CloseHandle(self.h)
