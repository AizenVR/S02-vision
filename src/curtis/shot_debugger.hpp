
// ================================================================================
// TG Bot: t.me/imguisource_bot
// Main Channel (ImGui Source): t.me/ImGui_Source_FIXNEY
// Reserve Channel (shit src 🧨): t.me/il2cpp_src
// ================================================================================

#pragma once

#include <array>
#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <new>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/ptrace.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

// External debugger with a separate guardian. The guardian owns all ptrace
// stops and restores both instructions before detaching, including parent death.
// Its child path uses fixed storage and does not touch the overlay's mutexes.
namespace shot_debugger {
inline int program_argc=0;
inline char** program_argv=nullptr;
inline void set_arguments(int argc,char** argv) { program_argc=argc; program_argv=argv; }
struct registers { uint64_t x[31]{},sp{},pc{},pstate{}; };
static_assert(sizeof(registers)==272);
struct shared {
    std::atomic<int> run{1},phase{0},ready{0},error{0};
    std::atomic<uint64_t> entries{0},returns{0};
    registers regs;
    int tid{},event{};
};
static_assert(std::atomic<int>::is_always_lock_free && std::atomic<uint64_t>::is_always_lock_free);
inline int64_t milliseconds() {
    timespec value{}; clock_gettime(CLOCK_MONOTONIC,&value);
    return value.tv_sec*1000LL+value.tv_nsec/1000000;
}
inline volatile sig_atomic_t interrupted=0;
inline void signal_stop(int) { interrupted=1; }
constexpr uint32_t breakpoint=0xd4200000u|(0x471u<<5);
struct instruction { uint64_t address{}; uint32_t original{}; bool installed{}; };
struct thread { int tid{}; bool stopped{}; };

class guardian {
    shared& shared_;
    int target_,parent_;
    std::array<thread,512> threads_{};
    size_t count_{};
    instruction entry_,finish_;
    uint64_t stack_size_;
    bool live() const { return shared_.run.load(std::memory_order_acquire) && !interrupted && getppid()==parent_; }
    thread* find(int tid) {
        for (size_t i=0;i<count_;++i) if (threads_[i].tid==tid) return &threads_[i];
        return nullptr;
    }
    bool add(int tid,bool stopped=false) {
        if (auto* t=find(tid)) { t->stopped=stopped; return true; }
        for (auto& t:threads_) if (!t.tid) {
            t={tid,stopped}; count_=size_t(&t-threads_.data())+1>count_ ? size_t(&t-threads_.data())+1 : count_;
            return true;
        }
        shared_.error.store(ENOSPC); return false;
    }
    bool enumerate() {
        char path[64]; std::snprintf(path,sizeof(path),"/proc/%d/task",target_);
        const int fd=open(path,O_RDONLY|O_DIRECTORY|O_CLOEXEC);
        if (fd<0) return false;
        struct directory_entry { uint64_t ino; int64_t off; uint16_t reclen; uint8_t type; char name[1]; };
        std::array<char,8192> buffer{};
        bool ok=true;
        while (ok) {
            const long length=syscall(SYS_getdents64,fd,buffer.data(),buffer.size());
            if (length<=0) break;
            for (long offset=0;offset<length;) {
                const auto* item=reinterpret_cast<const directory_entry*>(buffer.data()+offset);
                if (item->reclen<20 || offset+item->reclen>length) { ok=false; break; }
                int tid=0;
                for (const char* p=item->name;*p>='0' && *p<='9';++p) tid=tid*10+(*p-'0');
                if (tid>0 && !find(tid)) {
                    if (ptrace(PTRACE_SEIZE,tid,nullptr,reinterpret_cast<void*>(PTRACE_O_TRACECLONE))<0) {
                        if (errno!=ESRCH) { shared_.error.store(errno); ok=false; break; }
                    } else if (!add(tid)) { ptrace(PTRACE_DETACH,tid,nullptr,nullptr); ok=false; break; }
                }
                offset+=item->reclen;
            }
        }
        close(fd);
        return ok && count_;
    }
    int wait_event(int& status) {
        const int tid=waitpid(-1,&status,__WALL|WNOHANG);
        if (tid<=0) return tid;
        auto* t=find(tid);
        if (WIFEXITED(status) || WIFSIGNALED(status)) { if (t) *t={}; return 0; }
        if (!WIFSTOPPED(status)) return 0;
        if (!t) { if (!add(tid,true)) return -1; t=find(tid); }
        t->stopped=true;
        if ((unsigned(status)>>16)==PTRACE_EVENT_CLONE) {
            unsigned long child=0;
            if (ptrace(PTRACE_GETEVENTMSG,tid,nullptr,&child)==0 && child) add(int(child));
        }
        return tid;
    }
    bool freeze() {
        for (size_t i=0;i<count_;++i) if (threads_[i].tid && !threads_[i].stopped)
            if (ptrace(PTRACE_INTERRUPT,threads_[i].tid,nullptr,nullptr)<0 && errno==ESRCH) threads_[i]={};
        const auto deadline=milliseconds()+1000;
        while (milliseconds()<deadline) {
            int status=0;
            while (wait_event(status)>0) {}
            bool all=true,any=false;
            for (size_t i=0;i<count_;++i) if (threads_[i].tid) { any=true; all=all && threads_[i].stopped; }
            if (all) return any;
            usleep(500);
        }
        shared_.error.store(ETIMEDOUT); return false;
    }
    int stopped_tid() const {
        for (size_t i=0;i<count_;++i) if (threads_[i].tid && threads_[i].stopped) return threads_[i].tid;
        return 0;
    }
    bool patch(instruction& instruction,bool restore) {
        const int tid=stopped_tid();
        if (!tid) return !instruction.installed;
        const auto address=instruction.address&~uint64_t(7);
        const unsigned shift=unsigned(instruction.address&7)*8;
        errno=0;
        const auto word=uint64_t(ptrace(PTRACE_PEEKTEXT,tid,reinterpret_cast<void*>(address),nullptr));
        if (word==uint64_t(-1) && errno) return false;
        const auto current=uint32_t(word>>shift);
        const auto expected=restore ? breakpoint : instruction.original;
        const auto replacement=restore ? instruction.original : breakpoint;
        if (current==replacement) { instruction.installed=!restore; return true; }
        if (current!=expected) { shared_.error.store(ESTALE); return false; }
        const auto changed=(word&~(uint64_t(0xffffffff)<<shift))|(uint64_t(replacement)<<shift);
        if (ptrace(PTRACE_POKETEXT,tid,reinterpret_cast<void*>(address),reinterpret_cast<void*>(changed))<0) {
            shared_.error.store(errno); return false;
        }
        instruction.installed=!restore;
        return true;
    }
    void resume(int tid,int signal=0) {
        if (ptrace(PTRACE_CONT,tid,nullptr,reinterpret_cast<void*>(intptr_t(signal)))==0)
            if (auto* t=find(tid)) t->stopped=false;
    }
    bool handle(int tid,int status) {
        const auto event=unsigned(status)>>16;
        if (event) { resume(tid); return true; }
        const int signal=WSTOPSIG(status);
        if (signal!=SIGTRAP) { resume(tid,signal==SIGSTOP ? 0 : signal); return true; }
        registers regs;
        iovec io{&regs,sizeof(regs)};
        if (ptrace(PTRACE_GETREGSET,tid,reinterpret_cast<void*>(1),&io)<0 || io.iov_len!=sizeof(regs)) return false;
        const bool entering=regs.pc==entry_.address;
        const bool leaving=regs.pc==finish_.address;
        if (!entering && !leaving) { resume(tid,SIGTRAP); return true; }
        shared_.regs=regs; shared_.tid=tid; shared_.event=entering ? 1 : 2;
        if (entering) ++shared_.entries; else ++shared_.returns;
        shared_.phase.store(1,std::memory_order_release);
        const auto deadline=milliseconds()+1000;
        while (live() && shared_.phase.load(std::memory_order_acquire)==1 && milliseconds()<deadline) usleep(100);
        if (!live()) return false;
        if (shared_.phase.load(std::memory_order_acquire)!=2) { shared_.error.store(ETIMEDOUT); return false; }
        // The only displaced instructions are verified SUB/ADD SP immediates.
        // Emulating them avoids an unpatched window or an extra single-step.
        regs.sp=entering ? regs.sp-stack_size_ : regs.sp+stack_size_;
        regs.pc+=4;
        io={&regs,sizeof(regs)};
        if (ptrace(PTRACE_SETREGSET,tid,reinterpret_cast<void*>(1),&io)<0) return false;
        shared_.phase.store(0,std::memory_order_release);
        resume(tid);
        return true;
    }
public:
    guardian(shared& value,int target,int parent,uint64_t entry,uint64_t finish,uint64_t stack_size)
        :shared_(value),target_(target),parent_(parent),
         entry_{entry,uint32_t(0xd10003ffu|(stack_size<<10))},
         finish_{finish,uint32_t(0x910003ffu|(stack_size<<10))},stack_size_(stack_size) {}
    void run() {
        if (live() && enumerate() && freeze() && patch(entry_,false) && patch(finish_,false)) {
            shared_.ready.store(1,std::memory_order_release);
            for (size_t i=0;i<count_;++i) if (threads_[i].tid) resume(threads_[i].tid);
            while (live()) {
                int status=0;
                const int tid=wait_event(status);
                if (tid<0) break;
                if (tid>0 && !handle(tid,status)) break;
                if (!tid) {
                    bool any=false;
                    for (size_t i=0;i<count_;++i) any=any || threads_[i].tid;
                    if (!any) break;
                    usleep(100);
                }
            }
        }
        shared_.ready.store(0,std::memory_order_release);
        // A parent can be killed while a breakpoint is installed. The guardian
        // stays alive under a distinct process title until cleanup is complete.
        freeze();
        if (entry_.installed) patch(entry_,true);
        if (finish_.installed) patch(finish_,true);
        for (size_t i=0;i<count_;++i) if (threads_[i].tid)
            ptrace(PTRACE_DETACH,threads_[i].tid,nullptr,nullptr);
        shared_.phase.store(0,std::memory_order_release);
        shared_.run.store(0,std::memory_order_release);
    }
};

class session {
    shared* shared_{};
    int child_{},target_{};
public:
    ~session() { stop(); }
    bool start(int target,uint64_t entry,uint64_t finish,uint64_t stack_size) {
        if (child_) return target==target_;
        void* region=mmap(nullptr,sizeof(shared),PROT_READ|PROT_WRITE,MAP_SHARED|MAP_ANONYMOUS,-1,0);
        if (region==MAP_FAILED) return false;
        shared_=new(region) shared;
        const int parent=getpid();
        child_=fork();
        if (child_<0) { munmap(shared_,sizeof(shared)); shared_=nullptr; child_=0; return false; }
        if (!child_) {
            interrupted=0;
            signal(SIGTERM,signal_stop); signal(SIGINT,signal_stop); signal(SIGHUP,signal_stop);
            prctl(PR_SET_PDEATHSIG,SIGTERM);
            prctl(PR_SET_NAME,"vision-shot-sync");
            // start.sh stops the overlay by its original command line. The
            // guardian needs time to detach when that parent disappears.
            if (program_argv && program_argc>0) {
                const size_t length=std::strlen(program_argv[0]);
                for (int i=1;i<program_argc;++i) std::memset(program_argv[i],0,std::strlen(program_argv[i]));
                std::memset(program_argv[0],0,length);
                std::memcpy(program_argv[0],"vision-shot-sync",length<15 ? length : 15);
            }
            guardian worker(*shared_,target,parent,entry,finish,stack_size);
            worker.run();
            _exit(0);
        }
        target_=target;
        return true;
    }
    bool ready() const { return shared_ && shared_->ready.load(std::memory_order_acquire); }
    bool running() const { return shared_ && shared_->run.load(std::memory_order_acquire); }
    int error() const { return shared_ ? shared_->error.load() : 0; }
    int target() const { return target_; }
    uint64_t entries() const { return shared_ ? shared_->entries.load() : 0; }
    bool paused() const { return shared_ && running() && shared_->phase.load(std::memory_order_acquire)==1; }
    template<class Callback> bool poll(Callback&& callback) {
        if (!paused()) return false;
        callback(shared_->event,shared_->tid,shared_->regs);
        shared_->phase.store(2,std::memory_order_release);
        return true;
    }
    void stop() {
        if (!child_) return;
        shared_->run.store(0,std::memory_order_release);
        int status=0;
        while (waitpid(child_,&status,0)<0 && errno==EINTR) {}
        munmap(shared_,sizeof(shared)); shared_=nullptr; child_=target_=0;
    }
};
} // namespace shot_debugger
