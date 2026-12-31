#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

// Snap targets use coordinates relative to the model's bounding box.
// The same normalized offsets are consumed by the live ESP renderer; no
// separate screen-size-dependent layout is stored in a user profile.
namespace preview::snap_layout {
struct Point { float x = 0.f, y = 0.f; };
struct Rect {
    Point min{}, max{};
    float width() const { return max.x - min.x; }
    float height() const { return max.y - min.y; }
    Point center() const { return {(min.x+max.x)*.5f, (min.y+max.y)*.5f}; }
};
struct Target { const char* label; Point uv; };
inline constexpr std::array<Target, 11> kTargets{{
    {"Topo", {0.50f,-0.16f}},
    {"Cabeca", {0.50f, 0.08f}},
    {"Peito", {0.50f, 0.34f}},
    {"Centro", {0.50f, 0.52f}},
    {"Quadril", {0.50f, 0.76f}},
    {"Pes", {0.50f, 0.95f}},
    {"Baixo", {0.50f, 1.14f}},
    {"Esquerda", {-0.23f,0.50f}},
    {"Direita", {1.23f,0.50f}},
    {"Superior Esq.", {-0.20f,-0.05f}},
    {"Superior Dir.", {1.20f,-0.05f}}
}};
struct Result { int index = -1; Point delta{}; float distance = std::numeric_limits<float>::infinity(); };
inline Point screen_position(const Target& target, Rect body) {
    return {body.min.x + target.uv.x*body.width(),
            body.min.y + target.uv.y*body.height()};
}
inline float dist2(Point a, Point b) {
    const float dx=a.x-b.x, dy=a.y-b.y;
    return dx*dx+dy*dy;
}
inline Result nearest(Point dragged, Rect body, float radius_px = 46.f,
                      const std::vector<Point>& occupied = {}) {
    Result result;
    if (!std::isfinite(dragged.x) || !std::isfinite(dragged.y) ||
        !(body.width() > 1.f && body.height() > 1.f)) return result;
    const float r2 = radius_px * radius_px;
    for (size_t i=0;i<kTargets.size();++i) {
        const Point aim = screen_position(kTargets[i], body);
        const float d=dist2(dragged,aim);
        if (d>r2 || d>=result.distance*result.distance) continue;
        bool overlap = false;
        for (const Point& other : occupied) {
            // Adjacent components remain separated after drop.
            if (dist2(aim, other) < 24.f*24.f) { overlap=true; break; }
        }
        if (overlap) continue;
        result.index=int(i);
        result.delta={aim.x-dragged.x,aim.y-dragged.y};
        result.distance=std::sqrt(d);
    }
    return result;
}

// Each draggable ESP component has its own meaningful sockets. A generic
// head/chest/hip grid placed e.g. the centre of a long health bar on the head
// and made labels overlap. The dock coordinates below describe the centre of
// the *whole component*, accounting for its rendered width and height.
// Element indices are the preview Item indices (Box..Skeleton).
struct Socket { const char* label; Point center; };
struct DockResult {
    int index = -1;
    Point center{};
    float distance = std::numeric_limits<float>::infinity();
};
inline std::vector<Socket> traditional_sockets(int element, Rect body,
                                               Point component_size) {
    std::vector<Socket> sockets;
    if (!(body.width() > 1.f && body.height() > 1.f) ||
        !std::isfinite(component_size.x) || !std::isfinite(component_size.y))
        return sockets;
    const float w = std::max(component_size.x,1.f);
    const float h = std::max(component_size.y,1.f);
    const float gap = std::clamp(body.width()*0.045f, 5.f, 11.f);
    const float cx = (body.min.x+body.max.x)*.5f;
    const float cy = (body.min.y+body.max.y)*.5f;
    const float left = body.min.x-gap-w*.5f;
    const float right = body.max.x+gap+w*.5f;
    const float above = body.min.y-gap-h*.5f;
    const float below = body.max.y+gap+h*.5f;
    const float head = body.min.y+body.height()*.10f;
    const float chest = body.min.y+body.height()*.34f;
    switch (element) {
    case 0: // ESP box always follows the actor bounds.
        sockets.push_back({"Corpo",{cx,cy}});
        break;
    case 1: // Name above the head, or alongside top corners.
        sockets.push_back({"Nome acima",{cx,above}});
        sockets.push_back({"Nome abaixo",{cx,below}});
        sockets.push_back({"Nome esq.",{left,body.min.y+h*.5f}});
        sockets.push_back({"Nome dir.",{right,body.min.y+h*.5f}});
        break;
    case 2: // Health bar: classic left/right vertical placement.
        sockets.push_back({"Vida esquerda",{left,cy}});
        sockets.push_back({"Vida direita",{right,cy}});
        sockets.push_back({"Vida na cabeca",{cx,head}});
        sockets.push_back({"Vida no peito",{cx,chest}});
        break;
    case 3: // Distance at the right of the box or beneath the feet.
        sockets.push_back({"Dist. direita",{right,body.min.y+h*.5f}});
        sockets.push_back({"Dist. esquerda",{left,body.min.y+h*.5f}});
        sockets.push_back({"Dist. abaixo",{cx,below}});
        break;
    case 4: // Weapon icon below the box, centered on the feet.
        sockets.push_back({"Arma abaixo",{cx,below}});
        sockets.push_back({"Arma direita",{right,body.max.y-h*.5f}});
        sockets.push_back({"Arma esquerda",{left,body.max.y-h*.5f}});
        break;
    case 5: // Bomb icon top-right/left.
        sockets.push_back({"Bomba direita",{right,body.min.y+h*.5f}});
        sockets.push_back({"Bomba esquerda",{left,body.min.y+h*.5f}});
        break;
    case 6: // Head dot, with optional chest marker.
        sockets.push_back({"Cabeca",{cx,head}});
        sockets.push_back({"Peito",{cx,chest}});
        break;
    case 7: // The *end* of a screen-origin snapline docks on the actor.
        sockets.push_back({"Linha no topo",{cx,body.min.y}});
        sockets.push_back({"Linha no centro",{cx,cy}});
        sockets.push_back({"Linha nos pes",{cx,body.max.y}});
        break;
    case 8: // Direction line ends on the head or chest.
        sockets.push_back({"Alvo cabeca",{cx,head}});
        sockets.push_back({"Alvo peito",{cx,chest}});
        break;
    case 9: // Skeleton follows actor's 3D body.
        sockets.push_back({"Esqueleto",{cx,cy}});
        break;
    }
    return sockets;
}
inline DockResult nearest_traditional(int element, Point finger, Rect body,
                                      Point component_size, float radius_px=52.f,
                                      const std::vector<Point>& occupied={}) {
    DockResult out;
    if (!std::isfinite(finger.x) || !std::isfinite(finger.y) ||
        !std::isfinite(radius_px) || radius_px<=0.f) return out;
    const auto sockets=traditional_sockets(element,body,component_size);
    for(size_t i=0;i<sockets.size();++i) {
        const auto& socket=sockets[i];
        const float distance=std::sqrt(dist2(finger,socket.center));
        if (distance>radius_px || distance>=out.distance) continue;
        bool conflict=false;
        // Socket collisions are only relevant for small labels/icons. A
        // skeleton can (and must) coexist with the box and the head marker.
        if (element==1 || element==3 || element==4 || element==5) {
            for (const auto& other:occupied) {
                if (dist2(other,socket.center)<24.f*24.f) {
                    conflict=true; break;
                }
            }
        }
        if (conflict) continue;
        out.index=int(i);
        out.center=socket.center;
        out.distance=distance;
    }
    return out;
}

inline bool snap(float& x, float& y, Point dragged_center, Rect body,
                 const std::vector<Point>& occupied = {}, float radius = 46.f) {
    const Result result = nearest(dragged_center, body, radius, occupied);
    if (result.index < 0) return false;
    x = std::clamp(x + result.delta.x/body.width(),-3.f,3.f);
    y = std::clamp(y + result.delta.y/body.height(),-3.f,3.f);
    return true;
}
}
