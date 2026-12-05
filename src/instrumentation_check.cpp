#include "core.h"
#include "embedded.h"
#include <frida-core.h>
#include <iostream>
#include <thread>
extern "C" __declspec(dllexport) __declspec(noinline) float fpv_fixture_max(void *p)
{
    volatile float value = *static_cast<float *>(p);
    return value;
}
extern "C" __declspec(dllexport) __declspec(noinline) void fpv_fixture_spread(void *, void *, void *out)
{
    auto v = static_cast<double *>(out);
    v[0] = 0;
    v[1] = 0;
    v[2] = 0;
}
extern "C" __declspec(dllexport) __declspec(noinline) void fpv_fixture_run(double *out)
{
    float base = 600;
    out[0] = fpv_fixture_max(&base);
    fpv_fixture_spread(nullptr, nullptr, out + 1);
}
// Native own-child fixture for the exact pointer/FName/bool AddForce ABI.
extern "C" __declspec(dllexport) __declspec(noinline) void fpv_fixture_force(double *out, const double *force, uint64_t bone, bool accel)
{
    out[0]=force[0];out[1]=force[1];out[2]=force[2];out[3]=accel?1:0;
    out[4]=bone==0x1122334455667788ULL?1:0;
}
extern "C" __declspec(dllexport) __declspec(noinline) void fpv_fixture_force_run(double *out)
{
    double force[3]={7,8,9};
    fpv_fixture_force(out,force,0x1122334455667788ULL,false);
    out[5]=force[0];
}
namespace fpv
{
int instrumentation_check(const std::filesystem::path &out)
{
    std::filesystem::create_directories(out);
    wchar_t exe[32768]{};
    GetModuleFileNameW(nullptr, exe, 32768);
    std::wstring command = L"\"" + std::wstring(exe) + L"\" --native-fixture";
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
        return 1;
    frida_init();
    GError *error{};
    auto manager = frida_device_manager_new();
    auto device = frida_device_manager_get_device_by_type_sync(manager, FRIDA_DEVICE_TYPE_LOCAL, 3000, nullptr, &error);
    FridaSession *session{};
    FridaScript *script{};
    Json report = {{"fixture", "own_child_process_not_gameplay"}, {"passed", false}};
    auto require = [&] {
        if (error)
        {
            std::string s = error->message;
            g_error_free(error);
            error = nullptr;
            throw std::runtime_error(s);
        }
    };
    try
    {
        require();
        session = frida_device_attach_sync(device, pi.dwProcessId, nullptr, nullptr, &error);
        require();
        const std::string source = embedded_guidance+"\n"+embedded_guidance_checks+R"JS(
const m=Process.mainModule;
const maximum=m.getExportByName('fpv_fixture_max');
const spread=m.getExportByName('fpv_fixture_spread');
const run=new NativeFunction(m.getExportByName('fpv_fixture_run'),'void',['pointer']);
const original=new NativeFunction(maximum,'float',['pointer']);
const out=Memory.alloc(32);run(out);if(out.readDouble()!==600)throw new Error('baseline_float_return');
const replace=new NativeCallback(p=>original(p)*2,'float',['pointer']);Interceptor.replace(maximum,replace);
const hook=Interceptor.attach(spread,{onEnter(args){this.result=args[2];},onLeave(){this.result.writeDouble(123);this.result.add(8).writeDouble(456);this.result.add(16).writeDouble(789);}});
Interceptor.flush();run(out);
const hooked=[0,8,16,24].map(i=>out.add(i).readDouble());
if(hooked.join(',')!=='1200,123,456,789')throw new Error('native_ABI:'+hooked.join(','));
hook.detach();Interceptor.revert(maximum);Interceptor.flush();run(out);
const restored=[0,8,16,24].map(i=>out.add(i).readDouble());
if(restored.join(',')!=='600,0,0,0')throw new Error('restore_ABI:'+restored.join(','));
const forceTarget=m.getExportByName('fpv_fixture_force');
const forceRun=new NativeFunction(m.getExportByName('fpv_fixture_force_run'),'void',['pointer']);
const forceOut=Memory.alloc(48);forceRun(forceOut);
if([0,8,16,24,32,40].map(i=>forceOut.add(i).readDouble()).join(',')!=='7,8,9,0,1,7')throw Error('force_baseline');
const forceHook=Interceptor.attach(forceTarget,{onEnter(args){
  this.buffer=Memory.alloc(24);this.buffer.writeDouble(100);this.buffer.add(8).writeDouble(200);this.buffer.add(16).writeDouble(980);
  args[1]=this.buffer;args[3]=ptr(1);
},onLeave(){this.buffer=null;}});
Interceptor.flush();forceRun(forceOut);
const forceHooked=[0,8,16,24,32,40].map(i=>forceOut.add(i).readDouble());
if(forceHooked.join(',')!=='100,200,980,1,1,7')throw Error('force_pointer_name_bool_ABI:'+forceHooked);
forceHook.detach();Interceptor.flush();forceRun(forceOut);
const forceRestored=[0,8,16,24,32,40].map(i=>forceOut.add(i).readDouble());
if(forceRestored.join(',')!=='7,8,9,0,1,7')throw Error('force_hook_restore');
send({passed:true,hooked,restored,forceHooked,forceRestored,force_original_buffer_unchanged:true,native_guidance_checks:nativeGuidanceChecks,native_model_reports:nativeModelReports,native_recovery_reports:nativeRecoveryReports,native_attack_reports:nativeAttackReports,native_agility_reports:nativeAgilityReports});
)JS";
        script = frida_session_create_script_sync(session, source.c_str(), nullptr, nullptr, &error);
        require();
        g_signal_connect(script, "message", G_CALLBACK(+[](FridaScript *, const gchar *raw, GBytes *, gpointer data) {
                             auto &r = *static_cast<Json *>(data);
                             try
                             {
                                 auto j = Json::parse(raw);
                                 if (j.value("type", "") == "send")
                                     r.update(j["payload"]);
                                 else
                                     r["error"] = j;
                             }
                             catch (...)
                             {
                             }
                         }),
                         &report);
        frida_script_load_sync(script, nullptr, &error);
        require();
        auto deadline = Clock::now() + std::chrono::seconds(5);
        while (!report.value("passed", false) && !report.contains("error") && Clock::now() < deadline)
        {
            for (int i = 0; i < 128 && g_main_context_pending(nullptr); ++i)
                g_main_context_iteration(nullptr, FALSE);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    catch (const std::exception &e)
    {
        report["error"] = e.what();
    }
    if (script)
    {
        frida_script_unload_sync(script, nullptr, &error);
        if (error)
        {
            g_error_free(error);
            error = nullptr;
        }
        frida_unref(script);
    }
    if (session)
    {
        frida_session_detach_sync(session, nullptr, &error);
        if (error)
        {
            g_error_free(error);
            error = nullptr;
        }
        frida_unref(session);
    }
    if (device)
        frida_unref(device);
    frida_device_manager_close_sync(manager, nullptr, &error);
    if (error)
        g_error_free(error);
    frida_unref(manager);
    TerminateProcess(pi.hProcess, 0);
    WaitForSingleObject(pi.hProcess, 2000);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    std::ofstream(out / L"instrumentation-report.json") << report.dump(2);
    std::cout << report.dump(2) << '\n';
    return report.value("passed", false) ? 0 : 2;
}
} // namespace fpv
