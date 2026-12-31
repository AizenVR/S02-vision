#pragma once
// Password-protected profile envelope: PBKDF2-HMAC-SHA256 + ChaCha20 + HMAC-SHA256.
// Encrypt-then-MAC, independently derived keys, random salt and nonce per save.
#include <array>
#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <fcntl.h>
#include <unistd.h>

namespace ui::profile_crypto {
using Bytes = std::vector<uint8_t>;
using Digest = std::array<uint8_t, 32>;
inline uint32_t rotate_right(uint32_t x, unsigned n) { return (x >> n) | (x << (32 - n)); }
inline uint32_t rotate_left(uint32_t x, unsigned n) { return (x << n) | (x >> (32 - n)); }
inline uint32_t load32(const uint8_t* b) { return uint32_t(b[0]) | uint32_t(b[1]) << 8 | uint32_t(b[2]) << 16 | uint32_t(b[3]) << 24; }
inline void store32(uint8_t* b,uint32_t x) { for(int i=0;i<4;i++) b[i]=uint8_t(x >> (i*8)); }
inline void wipe(void* p,size_t n) { volatile uint8_t* b=(volatile uint8_t*)p; while(n--) *b++=0; }
inline bool random_bytes(uint8_t* dest,size_t len) {
    int fd=::open("/dev/urandom",O_RDONLY|O_CLOEXEC);
    if(fd<0) return false;
    size_t done=0;
    while(done<len) {
        ssize_t n=::read(fd,dest+done,len-done);
        if(n<0 && errno==EINTR) continue;
        if(n<=0) { ::close(fd); return false; }
        done+=size_t(n);
    }
    ::close(fd);
    return true;
}
inline Digest sha256(const uint8_t* data,size_t len) {
    static constexpr uint32_t k[64]={
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    uint32_t h[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    // Profiles are limited to 64KiB. This helper also supports small HMAC inputs.
    size_t blocks=(len+9+63)/64;
    std::array<uint8_t,64> block{};
    for(size_t b=0;b<blocks;b++) {
        block.fill(0);
        for(size_t i=0;i<64;i++) {
            size_t off=b*64+i;
            if(off<len) block[i]=data[off];
            else if(off==len) block[i]=0x80;
        }
        if(b+1==blocks) { uint64_t bits=uint64_t(len)*8; for(int i=0;i<8;i++) block[56+i]=uint8_t(bits>>(56-8*i)); }
        uint32_t w[64];
        for(int i=0;i<16;i++) w[i]=(uint32_t(block[i*4])<<24)|(uint32_t(block[i*4+1])<<16)|
            (uint32_t(block[i*4+2])<<8)|uint32_t(block[i*4+3]);
        for(int i=16;i<64;i++) {
            uint32_t s0=rotate_right(w[i-15],7)^rotate_right(w[i-15],18)^(w[i-15]>>3);
            uint32_t s1=rotate_right(w[i-2],17)^rotate_right(w[i-2],19)^(w[i-2]>>10);
            w[i]=w[i-16]+s0+w[i-7]+s1;
        }
        uint32_t a=h[0],bb=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],hh=h[7];
        for(int i=0;i<64;i++) {
            uint32_t s1=rotate_right(e,6)^rotate_right(e,11)^rotate_right(e,25);
            uint32_t t1=hh+s1+((e&f)^((~e)&g))+k[i]+w[i];
            uint32_t s0=rotate_right(a,2)^rotate_right(a,13)^rotate_right(a,22);
            uint32_t t2=s0+((a&bb)^(a&c)^(bb&c));
            hh=g;g=f;f=e;e=d+t1;d=c;c=bb;bb=a;a=t1+t2;
        }
        h[0]+=a;h[1]+=bb;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=hh;
        wipe(w,sizeof(w));
    }
    Digest out{};
    for(int i=0;i<8;i++) for(int j=0;j<4;j++) out[i*4+j]=uint8_t(h[i]>>(24-8*j));
    wipe(h,sizeof(h));
    return out;
}
inline Digest hmac(const uint8_t* key,size_t key_size,const uint8_t* msg,size_t msg_size) {
    uint8_t kb[64]={};
    if(key_size>64) { Digest k=sha256(key,key_size); std::memcpy(kb,k.data(),32); wipe(k.data(),32); }
    else if(key_size) std::memcpy(kb,key,key_size);
    Bytes inner(64+msg_size),outer(64+32);
    for(size_t i=0;i<64;i++) {inner[i]=kb[i]^0x36;outer[i]=kb[i]^0x5c;}
    if(msg_size) std::memcpy(inner.data()+64,msg,msg_size);
    Digest ih=sha256(inner.data(),inner.size());
    std::memcpy(outer.data()+64,ih.data(),32);
    Digest oh=sha256(outer.data(),outer.size());
    wipe(kb,sizeof(kb));wipe(ih.data(),32);wipe(inner.data(),inner.size());wipe(outer.data(),outer.size());
    return oh;
}
inline bool derive(const std::string& pass,const uint8_t salt[16],uint8_t output[64],uint32_t rounds=200000) {
    if(pass.size()<12 || pass.size()>96 || rounds<100000 || rounds>600000) return false;
    const uint8_t* key=reinterpret_cast<const uint8_t*>(pass.data());
    for(uint32_t b=1;b<=2;b++) {
        uint8_t message[20]; std::memcpy(message,salt,16);
        message[16]=uint8_t(b>>24); message[17]=uint8_t(b>>16);
        message[18]=uint8_t(b>>8); message[19]=uint8_t(b);
        Digest u=hmac(key,pass.size(),message,20);
        Digest t=u;
        for(uint32_t i=1;i<rounds;i++) {
            Digest v=hmac(key,pass.size(),u.data(),32);u=v;
            for(size_t j=0;j<32;j++) t[j]^=u[j];
        }
        std::memcpy(output+32*(b-1),t.data(),32);
        wipe(u.data(),32);wipe(t.data(),32);
    }
    return true;
}
inline void chacha_block(const uint8_t key[32],const uint8_t nonce[12],uint32_t counter,uint8_t out[64]) {
    const uint32_t initial[16]={0x61707865,0x3320646e,0x79622d32,0x6b206574,
        load32(key+0),load32(key+4),load32(key+8),load32(key+12),
        load32(key+16),load32(key+20),load32(key+24),load32(key+28),
        counter,load32(nonce),load32(nonce+4),load32(nonce+8)};
    uint32_t x[16];std::memcpy(x,initial,sizeof(x));
#define QR(a,b,c,d) x[a]+=x[b];x[d]^=x[a];x[d]=rotate_left(x[d],16); \
  x[c]+=x[d];x[b]^=x[c];x[b]=rotate_left(x[b],12); \
  x[a]+=x[b];x[d]^=x[a];x[d]=rotate_left(x[d],8); \
  x[c]+=x[d];x[b]^=x[c];x[b]=rotate_left(x[b],7)
    for(int i=0;i<10;i++) {
        QR(0,4,8,12); QR(1,5,9,13); QR(2,6,10,14); QR(3,7,11,15);
        QR(0,5,10,15); QR(1,6,11,12); QR(2,7,8,13); QR(3,4,9,14);
    }
#undef QR
    for(int i=0;i<16;i++) store32(out+4*i,x[i]+initial[i]);
    wipe(x,sizeof(x));
}
inline void chacha_xor(const uint8_t key[32],const uint8_t nonce[12],const Bytes& in,Bytes& out) {
    out.resize(in.size());
    uint8_t stream[64];
    for(size_t pos=0;pos<in.size();pos+=64) {
        chacha_block(key,nonce,1+uint32_t(pos/64),stream);
        size_t n=std::min(size_t(64),in.size()-pos);
        for(size_t i=0;i<n;i++) out[pos+i]=in[pos+i]^stream[i];
    }
    wipe(stream,sizeof(stream));
}
inline std::string hex(const uint8_t* p,size_t n) {
    static const char* t="0123456789abcdef";std::string s;s.reserve(n*2);
    for(size_t i=0;i<n;i++) {s+=t[p[i]>>4];s+=t[p[i]&15];}return s;
}
inline bool unhex(const std::string& s,Bytes& bytes) {
    if(s.size()%2 || s.size()>128*1024) return false;
    bytes.resize(s.size()/2);
    auto digit=[](char c)->int {if(c>='0'&&c<='9') return c-'0';if(c>='a'&&c<='f')return c-'a'+10;return -1;};
    for(size_t i=0;i<bytes.size();i++) {int a=digit(s[i*2]),b=digit(s[i*2+1]);if(a<0||b<0)return false;bytes[i]=uint8_t((a<<4)|b);}return true;
}
inline bool same_tag(const uint8_t* a,const uint8_t* b,size_t n) {
    uint8_t diff=0; for(size_t i=0;i<n;i++) diff|=a[i]^b[i];return diff==0;
}
inline Bytes mac_message(const std::string& name,const uint8_t salt[16],const uint8_t nonce[12],const Bytes& cipher) {
    const std::string prefix="AIZEN_ENCRYPTED_2:"+name+":";
    Bytes msg(prefix.begin(),prefix.end());
    msg.insert(msg.end(),salt,salt+16);msg.insert(msg.end(),nonce,nonce+12);
    msg.insert(msg.end(),cipher.begin(),cipher.end());
    return msg;
}
inline bool seal(const std::string& plaintext,const std::string& name,const std::string& pass,
                 std::string& salt_hex,std::string& nonce_hex,std::string& ciphertext_hex,std::string& tag_hex) {
    if(plaintext.size()>32000) return false;
    uint8_t salt[16],nonce[12],keys[64];
    if(!random_bytes(salt,16)||!random_bytes(nonce,12)||!derive(pass,salt,keys)) return false;
    Bytes input(plaintext.begin(),plaintext.end()),cipher;
    chacha_xor(keys,nonce,input,cipher);
    Bytes msg=mac_message(name,salt,nonce,cipher);
    Digest tag=hmac(keys+32,32,msg.data(),msg.size());
    salt_hex=hex(salt,16);nonce_hex=hex(nonce,12);
    ciphertext_hex=hex(cipher.data(),cipher.size());tag_hex=hex(tag.data(),tag.size());
    wipe(keys,sizeof(keys));wipe(tag.data(),32);wipe(input.data(),input.size());
    return true;
}
inline bool open(const std::string& name,const std::string& pass,
                 const std::string& salt_hex,const std::string& nonce_hex,
                 const std::string& ciphertext_hex,const std::string& tag_hex,std::string& plaintext) {
    Bytes salt,nonce,cipher,tag;
    if(!unhex(salt_hex,salt)||salt.size()!=16||!unhex(nonce_hex,nonce)||nonce.size()!=12||
       !unhex(ciphertext_hex,cipher)||!unhex(tag_hex,tag)||tag.size()!=32) return false;
    uint8_t keys[64];
    if(!derive(pass,salt.data(),keys)) return false;
    Bytes msg=mac_message(name,salt.data(),nonce.data(),cipher);
    Digest computed=hmac(keys+32,32,msg.data(),msg.size());
    bool valid=same_tag(tag.data(),computed.data(),32);
    wipe(computed.data(),32);
    if(!valid) { wipe(keys,sizeof(keys));return false; }
    Bytes plain;
    chacha_xor(keys,nonce.data(),cipher,plain);
    plaintext.assign(plain.begin(),plain.end());
    wipe(keys,sizeof(keys));wipe(plain.data(),plain.size());
    return true;
}
} // namespace ui::profile_crypto
