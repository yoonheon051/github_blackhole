// 셰이더에 적힌 설정값이 constants.h 와 같은지 확인 (CI). 다르면 1 로 끝남
//   셰이더는 C++ 헤더를 읽을 수 없어서 같은 값을 따로 적어 둠 → 한 곳만 바꾸는 실수를 막음
//   - hole.hlsl(Windows) 과 hole.frag(리눅스·프로필): 같은 이름 같은 값, constants.h 에 있는 이름이면 그 값과도 같음
//   - common.hlsli 의 B_CRIT = constants.h B_CRIT
//   - PI, 빛 점이 퍼지는 범위 REACH: Direct3D 와 OpenGL ES 셰이더끼리 같음
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <regex>
#include <sstream>
#include <string>

#include "physics/constants.h"

namespace {

int fails = 0;

void Check(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "OK  " : "FAIL", what.c_str());
    if (!ok) ++fails;
}

// "static const float NAME = 1.5;" / "const int NAME = 3;" 줄 → {NAME: 값}
std::map<std::string, double> ReadConsts(const std::string& rel) {
    std::ifstream f(std::string(BH_SRC_DIR) + "/" + rel, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    const std::string text = ss.str();
    static const std::regex re(R"((?:^|\n)\s*(?:static\s+)?const\s+(?:float|int)\s+([A-Z_][A-Z0-9_]*)\s*=\s*([-+0-9.eE]+)f?\s*;)");
    std::map<std::string, double> out;
    for (auto it = std::sregex_iterator(text.begin(), text.end(), re); it != std::sregex_iterator(); ++it) {
        out[(*it)[1].str()] = std::stod((*it)[2].str());
    }
    Check(!text.empty(), rel + ": 읽음 (" + std::to_string(out.size()) + "개)");
    return out;
}

bool Near(double a, double b) { return std::fabs(a - b) <= 1e-6 * std::max(1.0, std::fabs(b)); }

std::string Str(double v) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.10g", v);
    return buf;
}

}  // namespace

int main() {
    using namespace bh::phys;
    // 셰이더에 적힐 수 있는 constants.h 의 값
    const std::map<std::string, double> cpp = {
        {"FLOW_PERIOD", FLOW_PERIOD}, {"MIX_SHARPNESS", MIX_SHARPNESS}, {"TEX_P", TEX_P}, {"TEX_R", TEX_R},
        {"HORIZON", HORIZON},         {"B_CRIT", B_CRIT},               {"SPIN_SPEED", SPIN_SPEED},
        {"DOPPLER", DOPPLER},         {"GLOW", GLOW},                   {"LENS_A", LENS_A},
        {"R_IN", R_IN},               {"DISK_GAIN", DISK_GAIN},         {"PI", kPi},
    };

    const auto hlsl = ReadConsts("gfx/shaders/hole.hlsl");
    const auto glsl = ReadConsts("gles/shaders/hole.frag");
    Check(hlsl.size() >= 4, "hole.hlsl: 설정값을 4개 이상 찾음");
    Check(hlsl.size() == glsl.size(), "hole.hlsl 과 hole.frag 의 설정값 수가 같음");
    for (const auto& [name, v] : hlsl) {
        const auto g = glsl.find(name);
        Check(g != glsl.end() && Near(g->second, v),
              name + ": hole.hlsl " + Str(v) + " / hole.frag " + (g == glsl.end() ? "없음" : Str(g->second)));
        if (const auto c = cpp.find(name); c != cpp.end()) {
            Check(Near(v, c->second), name + ": 셰이더 " + Str(v) + " / constants.h " + Str(c->second));
        }
    }

    const auto common = ReadConsts("gfx/shaders/common.hlsli");
    Check(common.count("B_CRIT") && Near(common.at("B_CRIT"), B_CRIT),
          "B_CRIT: common.hlsli " + (common.count("B_CRIT") ? Str(common.at("B_CRIT")) : "없음") + " / constants.h " + Str(B_CRIT));
    const auto commonGl = ReadConsts("gles/shaders/common.glsl");
    Check(common.count("PI") && commonGl.count("PI") && Near(common.at("PI"), commonGl.at("PI")) &&
              Near(common.at("PI"), kPi),
          "PI: common.hlsli = common.glsl = kPi");

    const auto fxH = ReadConsts("gfx/shaders/fx.hlsl"), fxG = ReadConsts("gles/shaders/fx.vert"),
               band = ReadConsts("gfx/shaders/band.hlsl");
    Check(fxH.count("REACH") && fxG.count("REACH") && band.count("REACH") && Near(fxH.at("REACH"), fxG.at("REACH")) &&
              Near(fxH.at("REACH"), band.at("REACH")),
          "REACH: fx.hlsl = fx.vert = band.hlsl");

    std::printf(fails ? "\n다른 값 %d개\n" : "\n모두 같음\n", fails);
    return fails ? 1 : 0;
}
