#pragma once

// Navigation-only search index. These are controls already present in menu.cpp:
// selecting a result opens its existing tab; it never mutates settings.
#include <cctype>
#include <cstring>
#include <string>
#include <vector>

namespace ui::menu_search {

struct Entry {
    const char* label;
    const char* aliases;
    int tab;
    int subtab;
};

inline constexpr Entry entries[] = {
    {"Enable", "aim aimbot habilitar", 0, 0},
    {"Fire Check", "aim disparo fire check tiro", 0, 0},
    {"Suavidade", "aim smooth smoothing", 0, 0},
    {"Visible Check", "aim visibilidade", 0, 0},
    {"Partes do corpo", "aim multisselecao osso cabeca head pescoco peito quadril bone", 0, 0},
    {"Distancia maxima", "aim distancia alcance", 0, 0},
    {"Draw FOV", "aim circulo fov", 0, 0},
    {"FOV", "aim campo visao", 0, 0},
    {"Silent Aim", "silent tiro disparo", 0, 1},
    {"No Recoil", "aim recoil recuo controle", 0, 2},
    {"Chams 3D", "esp chams modelo malha independiente", 1, 1},
    {"Box", "esp jogadores caixa", 1, 0},
    {"Health bar", "esp hp barra vida", 1, 0},
    {"Health loss trail", "esp vida animacao", 1, 0},
    {"Bomber", "esp bomba", 1, 0},
    {"Distance", "esp distancia", 1, 0},
    {"Weapon ESP", "esp arma", 1, 0},
    {"Target line", "esp linha alvo", 1, 1},
    {"Linhas", "esp snapline", 1, 0},
    {"Head dot", "esp ponto cabeca", 1, 1},
    {"Destacar alvo proximo da mira", "esp alvo realce destaque", 1, 1},
    {"Skeleton", "esp esqueleto", 1, 0},
    {"Chapeu chines 3D", "esp china hat cone", 1, 1},
    {"Raio do chapeu", "esp cone tamanho", 1, 1},
    {"Juntas do esqueleto", "esp juntas skeleton", 1, 0},
    {"Tamanho das juntas", "esp espessura juntas", 1, 0},
    {"Box 3D", "esp caixa 3d", 1, 1},
    {"Espessura 3D", "esp espessura box", 1, 1},
    {"Setas fora da tela", "esp offscreen", 1, 1},
    {"Raio das setas", "esp offscreen range", 1, 1},
    {"Distance gradient", "esp gradiente", 1, 0},
    {"Box glow", "esp brilho", 1, 0},
    {"Glow radius", "esp brilho raio", 1, 0},
    {"Glow opacity", "esp transparencia brilho", 1, 0},
    {"ESP opacity", "esp transparencia", 1, 0},
    {"Box thickness", "esp espessura", 1, 0},
    {"Exibir radar", "esp radar 2d", 1, 1},
    {"Estilo radar", "esp radar circular quadrado direcional", 1, 1},
    {"Tamanho radar", "esp radar tamanho", 1, 1},
    {"Alcance radar", "esp radar alcance", 1, 1},
    {"Bomb Timer", "esp bomba tempo desarme", 1, 1},
    {"Third Person", "misc camera terceira pessoa", 2, 0},
    {"Distance camera", "misc terceira pessoa distancia", 2, 0},
    {"Height camera", "misc camera altura", 2, 0},
    {"Shoulder", "misc camera ombro", 2, 0},
    {"Rotation source", "misc camera rotacao", 2, 0},
    {"Camera pivot", "misc camera pivo", 2, 0},
    {"Camera FOV", "misc campo de visao", 2, 0},
    {"Eye height", "misc altura olho", 2, 0},
    {"Crosshair", "misc hud mira", 2, 1},
    {"Center dot", "misc hud ponto central", 2, 1},
    {"Contorno da mira", "misc hud outline crosshair", 2, 1},
    {"Line size", "misc hud mira tamanho", 2, 1},
    {"Line gap", "misc hud mira espaco", 2, 1},
    {"Line thickness", "misc hud mira espessura", 2, 1},
    {"FPS HUD", "misc hud contador fps", 2, 1},
    {"3D preview", "misc visualizacao 3d", 2, 1},
    {"Vinheta", "misc tela bordas vignette", 2, 2},
    {"Tonalizacao", "misc tela cor filtro", 2, 2},
    {"Chuva", "misc tela rain", 2, 2},
    {"Neve", "misc tela snow", 2, 2},
    {"Captura de tela", "streaming screenshot foto print", 4, 0},
    {"Gravacao", "streaming record video mp4", 4, 0},
    {"Perfis", "configs configuracoes salvar carregar", 5, 0},
    {"Salvar perfil", "configs salvar json", 5, 0},
    {"Carregar perfil", "configs carregar json", 5, 0},
};

inline std::string lowercase(const char* str) {
    std::string out;
    if (!str) return out;
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(str); *p; ++p)
        out.push_back(static_cast<char>(std::tolower(*p)));
    return out;
}

inline bool matches(const Entry& item, const char* query) {
    const std::string q = lowercase(query);
    if (q.find_first_not_of(' ') == std::string::npos) return false;
    const std::string target = lowercase(item.label) + " " + lowercase(item.aliases);
    size_t start = 0;
    while (start < q.size()) {
        while (start < q.size() && q[start] == ' ') ++start;
        if (start >= q.size()) break;
        size_t end = q.find(' ', start);
        if (end == std::string::npos) end = q.size();
        if (target.find(q.substr(start, end - start)) == std::string::npos) return false;
        start = end;
    }
    return true;
}

inline std::vector<const Entry*> find(const char* query, size_t limit = 30) {
    std::vector<const Entry*> matches_out;
    if (!query || !*query || !limit) return matches_out;
    for (const auto& item : entries) {
        if (!matches(item, query)) continue;
        matches_out.push_back(&item);
        if (matches_out.size() >= limit) break;
    }
    return matches_out;
}

inline constexpr const char* pages[] = {"Aim", "ESP", "Misc", "Skins", "Streaming", "Configs"};
inline constexpr const char* subpages[6][4] = {
    {"AIMBOT", "SILENTAIM", "RECOIL", ""},
    {"PLAYERS", "OTHERS", "", ""},
    {"Camera", "HUD", "Tela", "RAGE"},
    {"", "", "", ""},
    {"", "", "", ""},
    {"", "", "", ""}
};

} // namespace ui::menu_search
