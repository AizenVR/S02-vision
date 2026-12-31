#pragma once
// Cooperative raycast transport. The Unity application must install the
// matching ALUnityRaycastBridge component; this never calls functions in
// another process by treating an RVA as a pointer.
// Returns Unknown if the Unity runtime endpoint is missing, unresponsive,
// unauthorized, or when a matching response has not arrived yet.
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <sys/time.h>

namespace al_unity_raycast {
enum class Result : unsigned char { Unknown=0, Visible=1, Blocked=2 };
struct Point { float x,y,z; };
struct Query { uint32_t id; Point eye, target; };
struct Cache { Point eye{}, target{}; Result result=Result::Unknown; long long ms=0; long long last_sent=0; bool queued=false; };
inline long long now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
inline float sqdist(Point a, Point b) {
    const float x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;
    return x*x+y*y+z*z;
}
class Client {
    std::mutex m_;
    std::condition_variable cv_;
    std::unordered_map<uint32_t,Cache> cache_;
    std::deque<Query> queue_;
    std::thread worker_;
    std::string token_;
    int port_=47391;
    bool stop_=false;
    long long next_attempt_=0;

    Result call(const Query& q) {
        const int fd=::socket(AF_INET,SOCK_STREAM,0);
        if(fd<0) return Result::Unknown;
        timeval limit{}; limit.tv_usec=90000; // bounded background wait: 90 ms
        ::setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&limit,sizeof(limit));
        ::setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&limit,sizeof(limit));
        sockaddr_in dst{}; dst.sin_family=AF_INET; dst.sin_port=htons(uint16_t(port_));
        dst.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
        if(::connect(fd,reinterpret_cast<sockaddr*>(&dst),sizeof(dst))!=0){::close(fd);return Result::Unknown;}
        char request[256]{};
        const int count=std::snprintf(request,sizeof(request),
            "Q %s %u %.7g %.7g %.7g %.7g %.7g %.7g\n",
            token_.c_str(),q.id,q.eye.x,q.eye.y,q.eye.z,q.target.x,q.target.y,q.target.z);
        if(count<=0 || count>=int(sizeof(request)) ||
           ::send(fd,request,size_t(count),MSG_NOSIGNAL)!=count){::close(fd);return Result::Unknown;}
        char response[64]{}; size_t n=0;
        while(n+1<sizeof(response)) {
            const ssize_t r=::recv(fd,response+n,sizeof(response)-n-1,0);
            if(r<=0) break;
            n+=size_t(r); response[n]=0;
            if(std::memchr(response,'\n',n)) break;
        }
        ::close(fd);
        unsigned got=0; char state='U';
        if(std::sscanf(response,"R %u %c",&got,&state)!=2 || got!=q.id) return Result::Unknown;
        return state=='V'?Result::Visible:state=='B'?Result::Blocked:Result::Unknown;
    }
    void run() {
        for(;;) {
            Query q{};
            {
                std::unique_lock<std::mutex> lk(m_);
                cv_.wait(lk,[this]{return stop_ || !queue_.empty();});
                if(stop_) return;
                q=queue_.front(); queue_.pop_front();
            }
            Result result=Result::Unknown;
            const auto t=now_ms();
            if(t>=next_attempt_) {
                result=call(q);
                if(result==Result::Unknown) next_attempt_=now_ms()+750;
            }
            const auto done=now_ms();
            std::lock_guard<std::mutex> lk(m_);
            const auto it=cache_.find(q.id);
            if(it!=cache_.end()) {
                it->second.queued=false;
                it->second.eye=q.eye;it->second.target=q.target;
                it->second.result=result;it->second.ms=done;
            }
        }
    }
public:
    Client() {
        const char* secret=std::getenv("AL_RAYCAST_TOKEN");
        if(!secret || std::strlen(secret)<8 || std::strlen(secret)>40) return;
        for(const char* p=secret;*p;++p)
            if(!((*p>='a'&&*p<='z')||(*p>='A'&&*p<='Z')||(*p>='0'&&*p<='9')||*p=='-'||*p=='_')) return;
        token_=secret;
        if(const char* p=std::getenv("AL_RAYCAST_PORT")) {
            const int value=std::atoi(p); if(value>1023 && value<=65535) port_=value;
        }
        worker_=std::thread([this]{run();});
    }
    ~Client() {
        {std::lock_guard<std::mutex> lk(m_);stop_=true;}
        cv_.notify_all(); if(worker_.joinable())worker_.join();
    }
    Client(const Client&)=delete;Client& operator=(const Client&)=delete;
    bool configured() const {return !token_.empty();}
    Result query(uint32_t id, Point eye, Point target) {
        if(!configured() || !id || !std::isfinite(eye.x)||!std::isfinite(eye.y)||!std::isfinite(eye.z)||
           !std::isfinite(target.x)||!std::isfinite(target.y)||!std::isfinite(target.z))
            return Result::Unknown;
        const auto t=now_ms();
        std::lock_guard<std::mutex> lk(m_);
        if(cache_.size()>256) cache_.clear();
        Cache& c=cache_[id];
        const bool moved=sqdist(eye,c.eye)>.36f || sqdist(target,c.target)>.36f;
        const bool fresh=c.ms>0 && t-c.ms<180 && !moved;
        const Result response=fresh?c.result:Result::Unknown;
        if(!c.queued && (moved || t-c.last_sent>=140) && queue_.size()<24){
            c.queued=true;c.last_sent=t; queue_.push_back(Query{id,eye,target});cv_.notify_one();
        }
        return response;
    }
};
inline Client& client() {static Client c; return c;}
} // namespace al_unity_raycast
