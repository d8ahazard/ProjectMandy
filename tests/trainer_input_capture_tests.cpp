// Original Win32 shared-memory fixture. Uses only this test process's PID.
#include "../src/trainer/input_capture_lease.hpp"
#include <atomic>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
namespace {
unsigned checks{};
void check(bool yes,const char* why){++checks;if(!yes)throw std::runtime_error(why);}
struct HostMapping {
    HANDLE handle{};volatile LONG64* value{};
    HostMapping(){const auto name=mandy::input_capture_name(GetCurrentProcessId());
        handle=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,8,name.data());
        if(!handle)throw std::runtime_error("Creating CPU fixture mapping failed");
        value=static_cast<volatile LONG64*>(MapViewOfFile(handle,FILE_MAP_WRITE,0,0,8));
        if(!value){CloseHandle(handle);throw std::runtime_error("Mapping CPU fixture failed");}
        InterlockedExchange64(value,0);
    }
    ~HostMapping(){if(value)UnmapViewOfFile(const_cast<LONG64*>(value));if(handle)CloseHandle(handle);}
    std::uint64_t read()const{return static_cast<std::uint64_t>(InterlockedCompareExchange64(value,0,0));}
};
}
int main(){try{
    using namespace mandy;
    check(std::wstring(input_capture_name(42).data())==L"Local\\ProjectMandy.InputCapture.v1.42","exact single-backslash namespace and decimal PID");
    check(input_capture_deadline(false,999)==0&&input_capture_deadline(true,999)==2999,"offset-zero lease is a two-second absolute uptime deadline");
    check(input_capture_deadline(true,UINT64_MAX)==UINT64_MAX,"deadline overflow does not wrap into a fresh lease");
    check(input_capture_deadline(true,999,true)==(input_capture_native_page|2999),"native page mode occupies only the high flag bit; deadline remains bounded");
    check(input_capture_deadline(false,999,true)==0,"native release is zero, never a flag without a deadline");
    check(input_capture_deadline(true,UINT64_MAX,true)==0,"selective deadline overflow fails open");
    {
        InputCapturePublisher publisher;publisher.resume();SetLastError(0x11223344);
        publisher.publish(true,100);
        check(GetLastError()==0x11223344,"absent-map retry preserves incoming Win32 error");
        HostMapping host;publisher.publish(true,599);
        check(host.read()==0,"absent host mapping is not retried before500ms");
        publisher.publish(true,600);check(host.read()==2600,"first allowed retry opens host-created eight-byte mapping");
        publisher.publish(true,650,false);check(host.read()==2650,"callback immediately extends an already retained lease without reopening");
        publisher.publish(true,650,false,true);check(host.read()==(input_capture_native_page|2650),"callback switches to selective native ownership without changing mapping ABI");
        publisher.publish(false,651,false);check(host.read()==0,"callback release publishes zero immediately");
        publisher.publish(true,700);SetLastError(0x55667788);publisher.stop();
        check(host.read()==0&&GetLastError()==0x55667788,"stop zeros before unmapping and preserves Win32 error");
        publisher.publish(true,800);check(host.read()==0,"late callback cannot reopen after unload stop");
        publisher.resume();publisher.publish(true,900);check(host.read()==2900,"explicit subsequent plugin load can resume mapping ownership");
        publisher.stop();
    }
    {
        HostMapping host;
        {InputCapturePublisher publisher;publisher.publish(true,1000);check(host.read()==3000,"healthy script heartbeat uses retained mapping");}
        check(host.read()==0,"RAII destruction clears lease while host mapping remains alive");
    }
    {
        HostMapping host;InputCapturePublisher publisher;publisher.publish(false,1000);
        std::thread script([&]{for(unsigned i=0;i<1000;++i)publisher.publish(true,1000+i);});
        std::thread callback([&]{for(unsigned i=0;i<1000;++i)publisher.publish((i&1)!=0,1000+i,false);});
        script.join();callback.join();publisher.stop();check(host.read()==0,"concurrent callback/script heartbeat drains safely before handle release");
    }
    std::cout<<checks<<" input-capture mapping checks passed; fixture PID only, no game\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
