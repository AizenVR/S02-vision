#pragma once
#include <sys/ptrace.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <sys/syscall.h>
#include <sys/mman.h>
#include <asm/ptrace.h>
#include <elf.h>
#include <signal.h>
#include <dirent.h>
#include <dlfcn.h>
#include <array>
#include <initializer_list>
#include <mutex>
namespace native_engine_call {
inline bool scene_available=true;inline void set_available(bool value){scene_available=value;}
// Global mutex: only one session may hold UnityMain at a time.
// try_to_lock prevents render-thread stalls; callers retry next frame.
inline std::mutex g_session_mutex;
#if defined(__aarch64__)
inline int fault_pid=0;inline uint64_t fault_base=0;
inline bool quarantined(){return fault_pid==proc::pid&&fault_base==proc::lib;}
inline void quarantine(){fault_pid=proc::pid;fault_base=proc::lib;diag::log("NATIVECALL","Native calls suspended after failure until game restart pid=%d",proc::pid);}
// Helper threads inherit this name; TIDs can wrap. Select the oldest task.
inline int unity_thread(){int result=0;uint64_t oldest=UINT64_MAX;auto path=std::string("/proc/")+std::to_string(proc::pid)+"/task";auto* dir=opendir(path.c_str());if(!dir)return 0;while(auto* entry=readdir(dir)){int tid=atoi(entry->d_name);if(tid<=0)continue;FILE* f=fopen((path+"/"+entry->d_name+"/comm").c_str(),"r");if(!f)continue;char name[32]{};fgets(name,sizeof(name),f);fclose(f);if(strcmp(name,"UnityMain\n"))continue;f=fopen((path+"/"+entry->d_name+"/stat").c_str(),"r");if(!f)continue;char stat[2048]{};fgets(stat,sizeof(stat),f);fclose(f);char* tail=strrchr(stat,')');if(!tail)continue;char* save=nullptr;auto* token=strtok_r(tail+2," ",&save);uint64_t start=0;for(int field=3;token&&field<=22;++field,token=strtok_r(nullptr," ",&save))if(field==22)start=strtoull(token,nullptr,10);if(start&&start<oldest){oldest=start;result=tid;}}closedir(dir);return result;}
// The APK may also map the whole libc file read-only. Only its executable LOAD is callable.
inline uint64_t libc_function(const char* name){auto* fn=dlsym(RTLD_DEFAULT,name);Dl_info info{};if(!fn||!dladdr(fn,&info)||!info.dli_fbase)return 0;FILE* file=fopen((std::string("/proc/")+std::to_string(proc::pid)+"/maps").c_str(),"r");if(!file)return 0;char line[1024];uint64_t base=0;while(fgets(line,sizeof(line),file)){unsigned long a=0,b=0,offset=0;char permissions[8]{};if(sscanf(line,"%lx-%lx %7s %lx",&a,&b,permissions,&offset)==4&&strchr(permissions,'x')&&strstr(line,"/libc.so")){base=a-offset;break;}}fclose(file);return base?base+(uint64_t(fn)-uint64_t(info.dli_fbase)):0;}
struct session {
 int tid=0;user_pt_regs baseline{};user_fpsimd_state fp{};bool stopped=false,ready=false,failed=false;
 std::unique_lock<std::mutex> _lock;
 session():_lock(g_session_mutex,std::try_to_lock){
  // If another session (norecoil/anti-aim/skin-changer) already holds
  // UnityMain, bail immediately — caller retries next frame.
  if(!_lock.owns_lock())return;
  if(!scene_available||quarantined())return;
  tid=unity_thread();
  if(!tid||ptrace(PTRACE_SEIZE,tid,nullptr,nullptr)){tid=0;return;}
  if(ptrace(PTRACE_INTERRUPT,tid,nullptr,nullptr)){ptrace(PTRACE_DETACH,tid,nullptr,nullptr);tid=0;return;}
  int status=0;const auto limit = diag::now_ms() + 1000;
  while (diag::now_ms() < limit) {
   const auto got = waitpid(tid,&status,__WALL|WNOHANG);
   if (got == tid) { stopped = WIFSTOPPED(status); break; }
   if (got < 0 && errno != EINTR) break;
   usleep(500);
  }
  iovec gp{&baseline,sizeof(baseline)},fv{&fp,sizeof(fp)};
  ready=stopped&&ptrace(PTRACE_GETREGSET,tid,(void*)NT_PRSTATUS,&gp)==0&&ptrace(PTRACE_GETREGSET,tid,(void*)NT_PRFPREG,&fv)==0;
 }
 ~session(){
  if(tid){
   if(ready&&stopped){iovec gp{&baseline,sizeof(baseline)},fv{&fp,sizeof(fp)};ptrace(PTRACE_SETREGSET,tid,(void*)NT_PRSTATUS,&gp);ptrace(PTRACE_SETREGSET,tid,(void*)NT_PRFPREG,&fv);}
   ptrace(PTRACE_DETACH,tid,nullptr,nullptr);
  }
  // _lock released automatically here — next session can proceed
 }
 bool wait_return(int& status){
  const auto until=diag::now_ms()+1500;
  while(diag::now_ms()<until){auto r=waitpid(tid,&status,__WALL|WNOHANG);if(r==tid&&WIFSTOPPED(status)){
   stopped=true;const int signal=WSTOPSIG(status);
   // ART uses SIGPWR for thread suspension. Deliver asynchronous signals to
   // their handlers and finish the native call before restoring its context.
   if(signal==SIGXCPU||signal==SIGPWR||signal==SIGUSR1||signal==SIGUSR2||signal==SIGALRM||signal==SIGVTALRM||signal==SIGPROF||signal==SIGCHLD||signal==SIGURG||signal==SIGWINCH){
    if(ptrace(PTRACE_CONT,tid,nullptr,reinterpret_cast<void*>(static_cast<intptr_t>(signal))))return false;stopped=false;continue;
   }
   return true;
  }if(r<0&&errno!=EINTR)break;usleep(500);}
  if(!stopped&&ptrace(PTRACE_INTERRUPT,tid,nullptr,nullptr)==0)stopped=waitpid(tid,&status,__WALL)==tid&&WIFSTOPPED(status);
  return false;
 }
 bool call(uint64_t function,std::initializer_list<uint64_t> arguments,uint64_t& returned){
  returned=0;if(!ready||!stopped||failed||arguments.size()>8||!plausible(function))return false;auto registers=baseline;size_t at=0;for(auto argument:arguments)registers.regs[at++]=argument;registers.regs[30]=0;registers.pc=function;registers.sp&=~uint64_t(15);iovec gp{&registers,sizeof(registers)},fv{&fp,sizeof(fp)};
  if(ptrace(PTRACE_SETREGSET,tid,(void*)NT_PRSTATUS,&gp)||ptrace(PTRACE_SETREGSET,tid,(void*)NT_PRFPREG,&fv)||ptrace(PTRACE_CONT,tid,nullptr,nullptr)){failed=true;return false;}stopped=false;int status=0;const bool completed=wait_return(status);
  user_pt_regs result{};iovec out{&result,sizeof(result)};const bool got=stopped&&ptrace(PTRACE_GETREGSET,tid,(void*)NT_PRSTATUS,&out)==0;bool ok=completed&&got&&result.pc==0&&WSTOPSIG(status)==SIGSEGV;
  if(!ok){diag::log("NATIVEMODEL","tid=%d lr=%llx fp=%llx sp=%llx args=%llx,%llx,%llx",tid,(unsigned long long)result.regs[30],(unsigned long long)result.regs[29],(unsigned long long)result.sp,(unsigned long long)result.regs[0],(unsigned long long)result.regs[1],(unsigned long long)result.regs[2]);auto frame=result.regs[29];for(int i=0;i<12&&plausible(frame);++i){diag::log("NATIVEMODEL","frame=%llx return=%llx",(unsigned long long)frame,(unsigned long long)rpm<uint64_t>(frame+8));auto next=rpm<uint64_t>(frame);if(next<=frame||next-frame>65536)break;frame=next;}diag::log("NATIVEMODEL","call failed function=%llx pc=%llx signal=%d",(unsigned long long)function,(unsigned long long)result.pc,WIFSTOPPED(status)?WSTOPSIG(status):-1);failed=true;quarantine();return false;}returned=result.regs[0];return true;
 }
 bool unity(uint64_t rva,std::initializer_list<uint64_t> arguments,uint64_t& returned){return call(proc::lib+rva,arguments,returned);}
 // AAPCS64 passes float/double in v0-v7. The integer helper above cannot carry
 // them, so scalar Unity setters (fog distances, intensities) and Color values
 // (returned in v0-v3) need this variant. `out_singles` receives the result.
 bool call_float(uint64_t function,std::initializer_list<uint64_t> arguments,std::initializer_list<float> singles,uint64_t& returned,float* out_singles=nullptr,size_t out_count=0){
  returned=0;if(!ready||!stopped||failed||arguments.size()>8||singles.size()>8||!plausible(function))return false;
  if(out_singles&&out_count>8)return false;
  auto registers=baseline;size_t at=0;for(auto argument:arguments)registers.regs[at++]=argument;registers.regs[30]=0;registers.pc=function;registers.sp&=~uint64_t(15);
  auto vectors=fp;size_t lane=0;for(float single:singles){float word=single;std::memcpy(&vectors.vregs[lane++],&word,sizeof(word));}
  iovec gp{&registers,sizeof(registers)},fv{&vectors,sizeof(vectors)};
  if(ptrace(PTRACE_SETREGSET,tid,(void*)NT_PRSTATUS,&gp)||ptrace(PTRACE_SETREGSET,tid,(void*)NT_PRFPREG,&fv)||ptrace(PTRACE_CONT,tid,nullptr,nullptr)){failed=true;return false;}stopped=false;int status=0;const bool completed=wait_return(status);
  user_pt_regs result{};user_fpsimd_state result_fp{};iovec out{&result,sizeof(result)},out_fv{&result_fp,sizeof(result_fp)};
  const bool got=stopped&&ptrace(PTRACE_GETREGSET,tid,(void*)NT_PRSTATUS,&out)==0;bool ok=completed&&got&&result.pc==0&&WSTOPSIG(status)==SIGSEGV;
  if(ok&&out_singles&&out_count&&ptrace(PTRACE_GETREGSET,tid,(void*)NT_PRFPREG,&out_fv)!=0)ok=false;
  if(!ok){diag::log("NATIVEENV","float call failed function=%llx pc=%llx signal=%d",(unsigned long long)function,(unsigned long long)result.pc,WIFSTOPPED(status)?WSTOPSIG(status):-1);failed=true;quarantine();return false;}
  if(out_singles)for(size_t i=0;i<out_count;++i)std::memcpy(&out_singles[i],&result_fp.vregs[i],sizeof(float));
  returned=result.regs[0];return true;
 }
  bool unity_float(uint64_t rva,std::initializer_list<uint64_t> arguments,std::initializer_list<float> singles,uint64_t& returned,float* out_singles=nullptr,size_t out_count=0){return call_float(proc::lib+rva,arguments,singles,returned,out_singles,out_count);}
 };
#else
// x86_64 emulator build: the translated game executes JIT'd x86 code, so
// there is no ARM64 register frame to drive through ptrace. The session API
// stays available with the same signatures; every call simply reports
// unavailable the way an attach failure does on a device, and memory-backed
// features keep working with the same offsets against the ARM mappings.
inline int unity_thread(){return 0;}
inline uint64_t libc_function(const char*){return 0;}
struct session {
 int tid=0;bool ready=false,failed=false;
 bool call(uint64_t,std::initializer_list<uint64_t>,uint64_t& returned){returned=0;return false;}
 bool unity(uint64_t,std::initializer_list<uint64_t>,uint64_t& returned){returned=0;return false;}
 bool call_float(uint64_t,std::initializer_list<uint64_t>,std::initializer_list<float>,uint64_t& returned,float* out_singles=nullptr,size_t out_count=0){returned=0;return false;}
 bool unity_float(uint64_t,std::initializer_list<uint64_t>,std::initializer_list<float>,uint64_t& returned,float* out_singles=nullptr,size_t out_count=0){returned=0;return false;}
};
#endif
}
