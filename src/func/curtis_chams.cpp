
// ================================================================================
// Источник: @imguisource_bot | ImGui Source: @ImGui_Source_FIXNEY | shit src 🧨: @il2cpp_src
// ================================================================================

// CurtisDLC external mesh rendering. All GL commands target our EGL context.
#include "curtis_chams.hpp"
#include "../ui/cfg.hpp"
#include "../other/diag.hpp"
#ifndef CURTIS_CHAMS_GPU_TEST
#include "../game/player.hpp"
#include "visuals.hpp"
#include "../game/game.hpp"
#include "../other/memory.hpp"
#include "../curtis/chams_model.hpp"
#endif
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <cstddef>
#include <cstdint>
#include <unordered_map>

namespace vision_curtis_chams {
namespace {
using namespace chams_geometry;
struct Job { std::shared_ptr<const Mesh> mesh;std::array<Matrix,max_bones> palette;uint64_t revision{};bool visible{}; };
struct GpuMesh {
    GLuint vao{},vertices{},indices{},edges{};uint64_t revision{},used{};GLsizei triangles{},lines{};
    std::weak_ptr<const Mesh> geometry;
};
struct Gpu {
    EGLContext context=EGL_NO_CONTEXT;
    GLuint program{},halo_program{},ubo{},quad{},fbo{},color{},depth{},halo_fbo{},halo{};
    GLint view=-1,projection=-1,tint=-1,style=-1,halo_pixel=-1;
    int width{},height{};uint64_t frame{};long long retry_at{};
    size_t palette_stride=max_bones*sizeof(Matrix);
    std::vector<unsigned char> palettes;
    std::array<GpuMesh,16> meshes{};
} gpu;

// Preserve the caller's rendering state, including indexed UBO binding 0.
struct SavedGL {
    GLint draw{},read{},program{},vao{},array{},ubo{},indexed_ubo{},active{},texture{},renderbuffer{},unpack{};
    GLint viewport[4]{},scissor[4]{},depth_func{};
    GLint64 uniform_start{},uniform_size{};
    GLboolean depth_mask{},color_mask[4]{},enabled[9]{};
    GLfloat clear_color[4]{},clear_depth{},line_width{},depth_range[2]{};
    const GLenum caps[9]={GL_BLEND,GL_DEPTH_TEST,GL_CULL_FACE,GL_SCISSOR_TEST,GL_STENCIL_TEST,
        GL_RASTERIZER_DISCARD,GL_SAMPLE_ALPHA_TO_COVERAGE,GL_SAMPLE_COVERAGE,GL_POLYGON_OFFSET_FILL};
    SavedGL() {
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);
        glGetIntegerv(GL_CURRENT_PROGRAM,&program);glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&vao);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&array);glGetIntegerv(GL_UNIFORM_BUFFER_BINDING,&ubo);
        glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&unpack);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
        glGetIntegeri_v(GL_UNIFORM_BUFFER_BINDING,0,&indexed_ubo);
        glGetInteger64i_v(GL_UNIFORM_BUFFER_START,0,&uniform_start);glGetInteger64i_v(GL_UNIFORM_BUFFER_SIZE,0,&uniform_size);
        glGetIntegerv(GL_ACTIVE_TEXTURE,&active);glActiveTexture(GL_TEXTURE0);glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);
        glGetIntegerv(GL_RENDERBUFFER_BINDING,&renderbuffer);glGetIntegerv(GL_VIEWPORT,viewport);
        glGetIntegerv(GL_SCISSOR_BOX,scissor);glGetIntegerv(GL_DEPTH_FUNC,&depth_func);
        glGetBooleanv(GL_DEPTH_WRITEMASK,&depth_mask);glGetBooleanv(GL_COLOR_WRITEMASK,color_mask);
        glGetFloatv(GL_COLOR_CLEAR_VALUE,clear_color);glGetFloatv(GL_DEPTH_CLEAR_VALUE,&clear_depth);
        glGetFloatv(GL_LINE_WIDTH,&line_width);glGetFloatv(GL_DEPTH_RANGE,depth_range);
        for(size_t i=0;i<9;++i)enabled[i]=glIsEnabled(caps[i]);
    }
    ~SavedGL() {
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,GLuint(draw));glBindFramebuffer(GL_READ_FRAMEBUFFER,GLuint(read));
        glUseProgram(GLuint(program));glBindVertexArray(GLuint(vao));glBindBuffer(GL_ARRAY_BUFFER,GLuint(array));
        if(indexed_ubo&&uniform_size>0)glBindBufferRange(GL_UNIFORM_BUFFER,0,GLuint(indexed_ubo),GLintptr(uniform_start),GLsizeiptr(uniform_size));
        else glBindBufferBase(GL_UNIFORM_BUFFER,0,GLuint(indexed_ubo));
        glBindBuffer(GL_UNIFORM_BUFFER,GLuint(ubo));glBindTexture(GL_TEXTURE_2D,GLuint(texture));glActiveTexture(GLenum(active));
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER,GLuint(unpack));
        glBindRenderbuffer(GL_RENDERBUFFER,GLuint(renderbuffer));glViewport(viewport[0],viewport[1],viewport[2],viewport[3]);
        glScissor(scissor[0],scissor[1],scissor[2],scissor[3]);glDepthFunc(GLenum(depth_func));glDepthMask(depth_mask);
        glColorMask(color_mask[0],color_mask[1],color_mask[2],color_mask[3]);glLineWidth(line_width);
        glClearColor(clear_color[0],clear_color[1],clear_color[2],clear_color[3]);glClearDepthf(clear_depth);glDepthRangef(depth_range[0],depth_range[1]);
        for(size_t i=0;i<9;++i)if(enabled[i])glEnable(caps[i]);else glDisable(caps[i]);
    }
};
const char* vertex_shader=R"GLSL(#version 300 es
precision highp float;
layout(location=0) in vec3 aPosition;
layout(location=1) in vec3 aNormal;
layout(location=2) in vec4 aWeights;
layout(location=3) in uvec4 aBones;
layout(std140) uniform Skin { mat4 uBones[128]; };
uniform mat4 uView;
uniform mat4 uProjection;
out highp vec3 vNormal;
void main() {
    mat4 skin=uBones[aBones.x]*aWeights.x+uBones[aBones.y]*aWeights.y+
        uBones[aBones.z]*aWeights.z+uBones[aBones.w]*aWeights.w;
    vec4 camera=uView*skin*vec4(aPosition,1.0);
    gl_Position=uProjection*camera;
    vNormal=mat3(skin)*aNormal;
}
)GLSL";
const char* fragment_shader=R"GLSL(#version 300 es
precision highp float;
in highp vec3 vNormal;
uniform vec4 uTint;
uniform int uStyle;
out vec4 outColor;
void main() {
    vec3 color=uTint.rgb;
    if(uStyle==1) {
        vec3 n=normalize(vNormal+vec3(0.000001));
        float light=0.30+0.70*abs(dot(n,normalize(vec3(-0.38,0.72,0.58))));
        color*=light;
    }
    outColor=vec4(color,uTint.a);
}
)GLSL";
const char* quad_shader=R"GLSL(#version 300 es
precision highp float;
out vec2 vUv;
void main() {
    vec2 p=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2));
    vUv=p;gl_Position=vec4(p*2.0-1.0,0.0,1.0);
}
)GLSL";
// Accumulate the actual mesh colors so visible and hidden halos stay distinct.
const char* halo_color_shader=R"GLSL(#version 300 es
precision highp float;
in vec2 vUv;
uniform sampler2D uImage;
uniform vec2 uPixel;
out vec4 outColor;
void main() {
    vec4 base=texture(uImage,vUv);vec3 glowColor=vec3(0.0);float glow=0.0;
    for(int i=0;i<16;++i) {
        float angle=float(i)*0.3926990817;
        vec2 d=vec2(cos(angle),sin(angle))*uPixel;
        vec4 a=texture(uImage,vUv+d*3.0),b=texture(uImage,vUv+d*6.0);
        glow+=a.a*0.035+b.a*0.020;
        glowColor+=a.rgb*a.a*0.035+b.rgb*b.a*0.020;
    }
    float coverage=step(0.00001,base.a);
    float halo=glow*(1.0-coverage),alpha=clamp(base.a+halo,0.0,1.0);
    vec3 premultiplied=base.rgb*base.a+glowColor*(1.0-coverage);
    outColor=vec4(alpha>0.00001?premultiplied/alpha:vec3(0.0),alpha);
}
)GLSL";
GLuint shader(GLenum type,const char* source) {
    const GLuint object=glCreateShader(type);if(!object)return 0;
    glShaderSource(object,1,&source,nullptr);glCompileShader(object);GLint ok=0;glGetShaderiv(object,GL_COMPILE_STATUS,&ok);
    if(!ok){char log[1024]{};glGetShaderInfoLog(object,sizeof(log),nullptr,log);diag::log("CHAMS","shader compile: %s",log);glDeleteShader(object);return 0;}return object;
}
GLuint program(const char* vs,const char* fs) {
    const GLuint v=shader(GL_VERTEX_SHADER,vs),f=shader(GL_FRAGMENT_SHADER,fs);
    if(!v||!f){if(v)glDeleteShader(v);if(f)glDeleteShader(f);return 0;}
    const GLuint object=glCreateProgram();glAttachShader(object,v);glAttachShader(object,f);glLinkProgram(object);
    glDeleteShader(v);glDeleteShader(f);GLint ok=0;glGetProgramiv(object,GL_LINK_STATUS,&ok);
    if(!ok){char log[1024]{};glGetProgramInfoLog(object,sizeof(log),nullptr,log);diag::log("CHAMS","shader link: %s",log);glDeleteProgram(object);return 0;}return object;
}
void delete_mesh(GpuMesh& mesh) {
    if(mesh.vao)glDeleteVertexArrays(1,&mesh.vao);GLuint buffers[]={mesh.vertices,mesh.indices,mesh.edges};glDeleteBuffers(3,buffers);mesh={};
}
void release_gpu() {
    if(gpu.context!=EGL_NO_CONTEXT&&gpu.context==eglGetCurrentContext()) {
        for(auto& mesh:gpu.meshes)delete_mesh(mesh);
        if(gpu.program)glDeleteProgram(gpu.program);if(gpu.halo_program)glDeleteProgram(gpu.halo_program);
        glDeleteBuffers(1,&gpu.ubo);glDeleteVertexArrays(1,&gpu.quad);
        GLuint fbos[]={gpu.fbo,gpu.halo_fbo};glDeleteFramebuffers(2,fbos);
        GLuint textures[]={gpu.color,gpu.halo};glDeleteTextures(2,textures);glDeleteRenderbuffers(1,&gpu.depth);
    }gpu={};
}
bool initialize_gpu() {
    const auto context=eglGetCurrentContext();if(context==EGL_NO_CONTEXT){diagnostics.stage="Overlay EGL context unavailable";return false;}
    if(gpu.context!=context){release_gpu();gpu.context=context;}
    if(gpu.program)return true;
    if(diag::now_ms()<gpu.retry_at)return false;
    diagnostics.stage="OpenGL ES shader initialization";
    GLint limit=0;glGetIntegerv(GL_MAX_UNIFORM_BLOCK_SIZE,&limit);if(limit<int(max_bones*sizeof(Matrix)))return false;
    GLint alignment=0;glGetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT,&alignment);
    if(alignment<=0||alignment>65536)return false;
    gpu.palette_stride=(max_bones*sizeof(Matrix)+size_t(alignment)-1)/size_t(alignment)*size_t(alignment);
    gpu.program=program(vertex_shader,fragment_shader);
    if(!gpu.program){gpu.retry_at=diag::now_ms()+5000;return false;}
    gpu.view=glGetUniformLocation(gpu.program,"uView");gpu.projection=glGetUniformLocation(gpu.program,"uProjection");
    gpu.tint=glGetUniformLocation(gpu.program,"uTint");gpu.style=glGetUniformLocation(gpu.program,"uStyle");
    const GLuint block=glGetUniformBlockIndex(gpu.program,"Skin");if(block==GL_INVALID_INDEX){release_gpu();return false;}
    glUniformBlockBinding(gpu.program,block,0);glGenBuffers(1,&gpu.ubo);glGenVertexArrays(1,&gpu.quad);return true;
}
void texture(GLuint& id,int width,int height) {
    if(!id)glGenTextures(1,&id);glBindTexture(GL_TEXTURE_2D,id);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,width,height,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
}
bool allocate(int width,int height,bool glow) {
    GLint limit=0;glGetIntegerv(GL_MAX_TEXTURE_SIZE,&limit);
    if(width<2||height<2||width>limit||height>limit||uint64_t(width)*height>16777216)return false;
    const bool resize=gpu.width!=width||gpu.height!=height;
    if(!glow&&gpu.halo) {
        glDeleteTextures(1,&gpu.halo);glDeleteFramebuffers(1,&gpu.halo_fbo);gpu.halo=gpu.halo_fbo=0;
    }
    if(!gpu.fbo)glGenFramebuffers(1,&gpu.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER,gpu.fbo);
    if(resize||!gpu.color||!gpu.depth) {
        texture(gpu.color,width,height);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,gpu.color,0);
        if(!gpu.depth)glGenRenderbuffers(1,&gpu.depth);glBindRenderbuffer(GL_RENDERBUFFER,gpu.depth);
        glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,width,height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,gpu.depth);
    }
    if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)return false;
    if(glow&&(resize||!gpu.halo||!gpu.halo_fbo)) {
        if(!gpu.halo_fbo)glGenFramebuffers(1,&gpu.halo_fbo);glBindFramebuffer(GL_FRAMEBUFFER,gpu.halo_fbo);
        texture(gpu.halo,width,height);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,gpu.halo,0);
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)return false;
    }else if(resize&&gpu.halo){glDeleteTextures(1,&gpu.halo);gpu.halo=0;}
    gpu.width=width;gpu.height=height;glBindFramebuffer(GL_FRAMEBUFFER,gpu.fbo);return true;
}
void wire_buffer(GpuMesh& mesh,const Mesh& geometry,bool wire) {
    if(!wire&&mesh.edges){glDeleteBuffers(1,&mesh.edges);mesh.edges=0;}
    if(wire&&!mesh.edges) {
        glGenBuffers(1,&mesh.edges);glBindVertexArray(mesh.vao);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,mesh.edges);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,GLsizeiptr(geometry.edges.size()*4),geometry.edges.data(),GL_STATIC_DRAW);
    }
}
GpuMesh* resident(const Job& job,bool wire) {
    GpuMesh* slot=nullptr;
    for(auto& m:gpu.meshes) {
        if(m.vao&&(m.geometry.expired()||gpu.frame-m.used>180))delete_mesh(m);
        if(m.vao&&m.revision==job.revision){m.used=gpu.frame;wire_buffer(m,*job.mesh,wire);return &m;}
    }
    for(auto& m:gpu.meshes)if(!m.vao){slot=&m;break;}
    if(!slot)slot=&*std::min_element(gpu.meshes.begin(),gpu.meshes.end(),[](const auto& a,const auto& b){return a.used<b.used;});
    delete_mesh(*slot);glGenVertexArrays(1,&slot->vao);glGenBuffers(1,&slot->vertices);glGenBuffers(1,&slot->indices);
    glBindVertexArray(slot->vao);glBindBuffer(GL_ARRAY_BUFFER,slot->vertices);
    glBufferData(GL_ARRAY_BUFFER,GLsizeiptr(job.mesh->vertices.size()*sizeof(Vertex)),job.mesh->vertices.data(),GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,slot->indices);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,GLsizeiptr(job.mesh->indices.size()*4),job.mesh->indices.data(),GL_STATIC_DRAW);
    for(GLuint i=0;i<4;++i)glEnableVertexAttribArray(i);
    glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,position)));
    glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,normal)));
    glVertexAttribPointer(2,4,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,weights)));
    glVertexAttribIPointer(3,4,GL_UNSIGNED_SHORT,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,bones)));
    slot->revision=job.revision;slot->used=gpu.frame;slot->geometry=job.mesh;
    slot->triangles=GLsizei(job.mesh->indices.size());slot->lines=GLsizei(job.mesh->edges.size());
    wire_buffer(*slot,*job.mesh,wire);return slot;
}
GLuint render(const std::vector<Job>& jobs,const Matrix& view,const Matrix& projection,int width,int height) {
    SavedGL saved;
    if(!initialize_gpu())return 0;
    diagnostics.stage="Overlay framebuffer allocation";
    const int style=std::clamp(cfg::chams::style,0,3);
    if(!allocate(width,height,style==2))return 0;
    ++gpu.frame;
    for(auto& mesh:gpu.meshes)if(mesh.vao&&(mesh.geometry.expired()||gpu.frame-mesh.used>180))delete_mesh(mesh);
    for(GLenum cap:saved.caps)glDisable(cap);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);glViewport(0,0,width,height);
    glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);glDepthMask(GL_TRUE);glClearDepthf(1.f);glDepthRangef(0.f,1.f);
    glClearColor(0,0,0,0);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glUseProgram(gpu.program);glUniformMatrix4fv(gpu.view,1,GL_FALSE,&view.m11);glUniformMatrix4fv(gpu.projection,1,GL_FALSE,&projection.m11);
    glUniform1i(gpu.style,style);
    glBindBufferBase(GL_UNIFORM_BUFFER,0,gpu.ubo);glBindBuffer(GL_UNIFORM_BUFFER,gpu.ubo);
    gpu.palettes.resize(gpu.palette_stride*jobs.size());
    for(size_t i=0;i<jobs.size();++i)std::memcpy(gpu.palettes.data()+i*gpu.palette_stride,jobs[i].palette.data(),max_bones*sizeof(Matrix));
    glBufferData(GL_UNIFORM_BUFFER,GLsizeiptr(gpu.palettes.size()),gpu.palettes.data(),GL_STREAM_DRAW);
    for(size_t i=0;i<jobs.size();++i) {
        const auto& job=jobs[i];
        const auto& c=use_visible_color(cfg::chams::visible_color_enabled,job.visible)
            ?cfg::chams::visible_color:cfg::chams::color;
        const float alpha=std::clamp(c.w*cfg::chams::opacity*.01f,0.f,1.f);if(alpha<=0)continue;
        glUniform4f(gpu.tint,std::clamp(c.x,0.f,1.f),std::clamp(c.y,0.f,1.f),std::clamp(c.z,0.f,1.f),alpha);
        auto* mesh=resident(job,style==3);glBindVertexArray(mesh->vao);
        glBindBufferRange(GL_UNIFORM_BUFFER,0,gpu.ubo,GLintptr(i*gpu.palette_stride),max_bones*sizeof(Matrix));
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,style==3?mesh->edges:mesh->indices);
        if(style==3)glLineWidth(1.f);
        glDrawElements(style==3?GL_LINES:GL_TRIANGLES,style==3?mesh->lines:mesh->triangles,GL_UNSIGNED_INT,nullptr);
        ++diagnostics.drawn;diagnostics.triangles+=unsigned(mesh->triangles/3);
    }
    GLuint result=gpu.color;
    if(style==2) {
        if(!gpu.halo_program) {
            gpu.halo_program=program(quad_shader,halo_color_shader);
            if(gpu.halo_program) {
                glUseProgram(gpu.halo_program);glUniform1i(glGetUniformLocation(gpu.halo_program,"uImage"),0);
                gpu.halo_pixel=glGetUniformLocation(gpu.halo_program,"uPixel");
            }
        }
        if(!gpu.halo_program){diagnostics.stage="Glow shader unavailable";return 0;}
        glBindFramebuffer(GL_FRAMEBUFFER,gpu.halo_fbo);glDisable(GL_DEPTH_TEST);glUseProgram(gpu.halo_program);
        glBindVertexArray(gpu.quad);glBindTexture(GL_TEXTURE_2D,gpu.color);
        glUniform2f(gpu.halo_pixel,1.f/width,1.f/height);glDrawArrays(GL_TRIANGLES,0,3);result=gpu.halo;
    }
    diagnostics.stage="Ready";return result;
}

#ifndef CURTIS_CHAMS_GPU_TEST
struct ReadOnly {
    bool read(uint64_t address,void* output,size_t bytes) { return mem_read(address,output,bytes); }
    bool named(uint64_t object,const char* name) {
        if (!obj_ptr(object)) return false;
        const uint64_t klass=rpm<uint64_t>(object);
        std::string actual,space;
        return il2cpp::klass_identity(klass,actual,space)&&actual==name;
    }
};
struct PlayerCache { Cache skin;uint64_t object{},owner{},bindings{},renderer{},revision{};long long seen{},retry{};const char* error="Model unavailable"; };
std::array<PlayerCache,16> cache;
Workspace workspace;
std::vector<Job> frame_jobs;
long long last_draw_ms=0,last_render_ms=0;
uint64_t revision=0,process_base=0,world=0;int process_id=-1;
bool renderer_for(uint64_t object,uint64_t& bindings,uint64_t& renderer,const char*& stage) {
    ReadOnly read;chams_model::Result result;
    bindings=renderer=0;
    if(!chams_model::resolve(read,object,result,stage))return false;
    bindings=result.bindings;renderer=result.renderer;return true;
}
#endif
} // namespace

void shutdown() {
    release_gpu();
#ifndef CURTIS_CHAMS_GPU_TEST
    cache={};
    workspace={};std::vector<Job>().swap(frame_jobs);
    process_id=-1;process_base=world=0;last_draw_ms=last_render_ms=0;
#endif
}
void pause() {
    bool active=gpu.context!=EGL_NO_CONTEXT;
#ifndef CURTIS_CHAMS_GPU_TEST
    active=active||process_id!=-1;
#endif
    if(active)shutdown();
}
void begin_frame() {
    diagnostics={};
    if(!cfg::chams::enabled){pause();diagnostics.stage="Disabled";return;}
#ifndef CURTIS_CHAMS_GPU_TEST
    if(process_id!=-1&&diag::now_ms()-last_draw_ms>2000)pause();
#endif
    diagnostics.stage="Waiting for player / camera";
}
#ifndef CURTIS_CHAMS_GPU_TEST
void draw(const std::vector<Target>& targets,int width,int height,uint64_t scene) {
    if(!cfg::chams::enabled||cfg::chams::opacity<=0||
        (cfg::chams::color.w<=0&&(!cfg::chams::visible_color_enabled||cfg::chams::visible_color.w<=0)))return;
    if (!proc::lib || proc::pid<=0 || memv2::engine().epoch()==0) {diagnostics.stage="Verified session required";return;}
    if(process_id!=proc::pid||process_base!=proc::lib||world!=scene) {
        shutdown();process_id=proc::pid;process_base=proc::lib;world=scene;
    }
    ReadOnly read;auto& jobs=frame_jobs;jobs.clear();jobs.reserve(std::min(targets.size(),cache.size()));
    const long long now=diag::now_ms();unsigned discovery_budget=1;
    last_draw_ms=now;
    const char* failure="No eligible enemies";
    for(auto& c:cache)if(c.object&&now-c.seen>3000)c={};
    for(const auto& target:targets) {
        if(jobs.size()>=cache.size())break;++diagnostics.requested;
        uint64_t bindings=0,renderer=0;
        if(!renderer_for(target.object,bindings,renderer,failure))continue;
        PlayerCache* c=nullptr;
        for(auto& entry:cache)if(entry.object==target.object){c=&entry;break;}
        if(!c){c=&*std::min_element(cache.begin(),cache.end(),[](const auto& a,const auto& b){return a.seen<b.seen;});*c={};c->object=target.object;}
        c->seen=now;
        if(c->owner!=target.id||c->bindings!=bindings||c->renderer!=renderer){c->skin={};c->retry=0;c->owner=target.id;c->bindings=bindings;c->renderer=renderer;}
        if(!c->skin.geometry) {
            if(now<c->retry){failure=c->error;continue;}
            if(!discovery_budget){failure="Loading model geometry";continue;}
            --discovery_budget;
            std::array<const Cache*,16> shared{};
            for(size_t i=0;i<cache.size();++i)shared[i]=&cache[i].skin;
            if(!initialize(read,proc::lib,renderer,c->skin,failure,shared)){c->error=failure;c->retry=now+1000;continue;}
            c->revision=0;
            for(const auto& other:cache)if(&other!=c&&other.skin.geometry==c->skin.geometry&&other.revision){c->revision=other.revision;break;}
            if(!c->revision)c->revision=++revision;
            diag::log("CHAMS","read-only mesh renderer=%llx vertices=%zu triangles=%zu bones=%zu",
                (unsigned long long)renderer,c->skin.geometry->vertices.size(),c->skin.geometry->indices.size()/3,c->skin.geometry->bindposes.size());
        }
        const long long sample_started=diag::now_ms();
        Job job;job.mesh=c->skin.geometry;job.revision=c->revision;job.visible=target.visible;
        visuals::TransformLayoutInfo verified_layout{};
        if(!visuals::native_transform_layout(target.object,uint32_t(target.id),verified_layout)) {
            failure="VISION live rig transform layout unavailable";
            continue;
        }
        const TransformLayout layout{verified_layout.data,verified_layout.index,
                                     verified_layout.entries,verified_layout.parents};
        if(!sample(read,proc::lib,c->skin,target.position,job.palette,failure,layout,&workspace)) {
            if(std::strcmp(failure,"Mesh generation changed")==0){c->skin={};c->retry=0;}
            continue;
        }
        if(diag::now_ms()-sample_started>50){failure="Animation snapshot expired";continue;}
        uint64_t final_bindings=0,final_renderer=0;
        uint32_t owner=0;
        if(!mem_read(target.object+v100::net_object_id,&owner,sizeof(owner))||owner!=uint32_t(target.id)) {
            failure="Player ownership changed during sampling";continue;
        }
        if(!renderer_for(target.object,final_bindings,final_renderer,failure))continue;
        if(final_bindings!=bindings||final_renderer!=renderer){failure="Player model changed during sampling";continue;}
        jobs.push_back(std::move(job));
    }
    diagnostics.submitted=unsigned(jobs.size());
    if(jobs.empty()){
        diagnostics.stage=failure;if(gpu.context!=EGL_NO_CONTEXT&&now-last_render_ms>2000)release_gpu();
    }else {
        diagnostics.stage="Camera snapshot changed";
        matrix latest_view{},latest_projection{};
        if(visuals::camera_valid() && visuals::camera_matrices_direct()) {
            latest_view=visuals::view_matrix();latest_projection=visuals::proj_matrix();
            Matrix late_view{},late_projection{};
            static_assert(sizeof(late_view)==sizeof(latest_view));
            std::memcpy(&late_view,&latest_view,sizeof(late_view));std::memcpy(&late_projection,&latest_projection,sizeof(late_projection));
            const auto size=render_size(width,height,cfg::chams::render_scale);
            const GLuint image=render(jobs,late_view,late_projection,size.width,size.height);
            if(image)last_render_ms=now;
            if(image)ImGui::GetBackgroundDrawList()->AddImage(reinterpret_cast<ImTextureID>(static_cast<std::uintptr_t>(image)),{0,0},{float(width),float(height)},{0,1},{1,0});
        }
    }
    static long long last=0;
    if(diag::every(last,5000))diag::log("CHAMS","external read_only=1 requested=%u submitted=%u drawn=%u stage=%s",
        diagnostics.requested,diagnostics.submitted,diagnostics.drawn,diagnostics.stage);
}
#endif
} // namespace external_chams
