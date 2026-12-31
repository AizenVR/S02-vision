#pragma once
// Shared by the host recovery library and the ARM64 function compiled into the
// actual payload. This header intentionally needs no platform SDK headers.
namespace xuwyx::recovered {
__attribute__((always_inline)) inline bool project_world_values(const float* matrix,
    const float* point,const float* display,float* screen) noexcept {
    const float clip_w=__builtin_fmaf(matrix[11],point[2],
        __builtin_fmaf(matrix[3],point[0],point[1]*matrix[7]))+matrix[15];
    if (clip_w<=0.01f) return false;
    const float inverse_w=1.0f/clip_w;
    const float clip_x=__builtin_fmaf(matrix[8],point[2],
        __builtin_fmaf(matrix[0],point[0],matrix[4]*point[1]))+matrix[12];
    const float clip_y=__builtin_fmaf(matrix[9],point[2],
        __builtin_fmaf(matrix[1],point[0],matrix[5]*point[1]))+matrix[13];
    const float result_x=__builtin_fmaf(0.5f,display[0],(clip_x*inverse_w)*display[0]*0.5f);
    const float result_y=__builtin_fmaf(0.5f,display[1],(clip_y*inverse_w)*display[1]*-0.5f);
    screen[0]=result_x;
    screen[1]=result_y;
    unsigned bits_x,bits_y;
    __builtin_memcpy(&bits_x,&result_x,sizeof(bits_x));
    __builtin_memcpy(&bits_y,&result_y,sizeof(bits_y));
    return (bits_x&0x7fffffffU)<0x7f800000U && (bits_y&0x7fffffffU)<0x7f800000U;
}
}
