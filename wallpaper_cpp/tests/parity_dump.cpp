// C++ 계산 결과를 그대로 내보내서 Python 판(render.py·effects.py·triggers.py)과 수치로 비교 (check_parity.py 가 부름)
//   parity_dump geom <size> <scale> <spin> <출력 앞부분>   : BakeGeometry·ComputeDiskTexture → float32 원시 파일
//   parity_dump fx <size> <scale> <r> <g> <b> <t> <today> <사건 목록> <난수 파일> : HoleEffects 빛 점 목록
//   parity_dump calc < 입력                                 : 줄마다 계산 하나 (아래 Calc 참고)
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "github_values.h"
#include "physics/blackhole_model.h"
#include "scene/effects.h"
#include "scene/palette.h"

namespace {

bool Save(const std::string& path, const std::vector<float>& v) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(v.data(), sizeof(float), v.size(), f) == v.size();
    return std::fclose(f) == 0 && ok;
}

int Geom(int size, double scale, double spin, const std::string& out) {
    const auto g = bh::phys::BakeGeometry(size, scale, spin);
    const std::pair<const char*, const std::vector<float>*> arrays[] = {
        {"dAmp", &g.dAmp}, {"dPhi", &g.dPhi}, {"dOm", &g.dOm}, {"texRow", &g.texRow}, {"shadow", &g.shadow},
        {"glow", &g.glow}, {"th", &g.th}, {"lensX", &g.lensX}, {"lensY", &g.lensY}};
    for (const auto& [name, v] : arrays) {
        if (!Save(out + "." + name + ".f32", *v)) return 1;
    }
    for (int k = 0; k < 2; ++k) {
        if (!Save(out + ".tex" + std::to_string(k) + ".f32", bh::phys::ComputeDiskTexture(k))) return 1;
    }
    return 0;
}

int Fx(char** a) {
    const int size = std::atoi(a[0]);
    const float scale = static_cast<float>(std::atof(a[1]));
    const bh::Rgb tint{static_cast<float>(std::atof(a[2])), static_cast<float>(std::atof(a[3])),
                       static_cast<float>(std::atof(a[4]))};
    const double t = std::atof(a[5]);
    const int today = std::atoi(a[6]);
    const std::string spec = a[7];
    bh::HoleEffects fx;
    std::ifstream in(a[8]);
    std::vector<double> vals;
    for (double v; in >> v;) vals.push_back(v);
    fx.random().SetReplay(std::move(vals));   // Python 이 쓴 난수를 그대로
    fx.SetAmbient(today, 0.0);
    std::stringstream ss(spec);
    for (std::string item; std::getline(ss, item, ',');) {
        if (item.empty()) continue;
        const size_t colon = item.find(':');
        fx.Trigger(item.substr(0, colon), colon == std::string::npos ? 1 : std::atoi(item.c_str() + colon + 1), 0.0);
    }
    std::vector<bh::FxSplat> splats;
    bh::Rgb glow{};
    for (int k = 0; k / 30.0 <= t + 1e-6; ++k) fx.Build(k / 30.0, scale, tint, splats, glow);   // 30fps 로 t 까지
    const double c = (size - 1) / 2.0;
    std::printf("# glow %.6f %.6f %.6f\n", glow[0], glow[1], glow[2]);
    for (const auto& s : splats) {
        std::printf("%.5f %.5f %.5f %.6f %.5f %.5f %.5f\n", c + s.x * c, c + s.y * c, s.sigma * c, s.amp, s.r, s.g, s.b);
    }
    return 0;
}

// 입력 줄:  scale <n> | heat <시간> | spin <일수> | shares 이름=점수;이름=점수 | streak <오늘 기준 날:수,...>
int Calc() {
    for (std::string line; std::getline(std::cin, line);) {
        std::stringstream ss(line);
        std::string op, arg;
        ss >> op;
        std::getline(ss >> std::ws, arg);
        if (op == "scale") {
            std::printf("%.7f\n", bh::ContribToScale(std::atoi(arg.c_str())));
        } else if (op == "heat") {
            std::printf("%.7f\n", bh::IdleToHeat(static_cast<float>(std::atof(arg.c_str()))));
        } else if (op == "spin") {
            std::printf("%.7f\n", bh::StreakToSpin(std::atoi(arg.c_str())));
        } else if (op == "shares") {
            std::vector<std::pair<std::string, double>> score;
            std::stringstream s2(arg);
            for (std::string kv; std::getline(s2, kv, ';');) {
                const size_t eq = kv.find('=');
                if (eq != std::string::npos) score.emplace_back(kv.substr(0, eq), std::atof(kv.c_str() + eq + 1));
            }
            std::string out;
            for (const auto& [k, w] : bh::lnx::PickShares(score)) {
                char b[64];
                std::snprintf(b, sizeof(b), "=%.7f;", static_cast<double>(w));
                out += k + b;
            }
            std::printf("%s\n", out.c_str());
        } else if (op == "streak") {
            const int today = bh::lnx::LocalToday();
            std::vector<bh::lnx::DayCount> cal;
            std::stringstream s2(arg);
            for (std::string kv; std::getline(s2, kv, ',');) {
                const size_t c = kv.find(':');
                if (c != std::string::npos) cal.push_back({today + std::atoi(kv.c_str()), std::atoi(kv.c_str() + c + 1)});
            }
            int streak = 0;
            float idle = 0;
            bh::lnx::StreakAndIdle(cal, today, static_cast<double>(std::time(nullptr)), streak, idle);
            std::printf("%d %.4f\n", streak, static_cast<double>(idle));
        } else {
            std::printf("?\n");
        }
        std::fflush(stdout);
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    const std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "geom" && argc == 6) return Geom(std::atoi(argv[2]), std::atof(argv[3]), std::atof(argv[4]), argv[5]);
    if (mode == "fx" && argc == 11) return Fx(argv + 2);
    if (mode == "calc") return Calc();
    std::fprintf(stderr, "쓰는 법: parity_dump geom|fx|calc ... (check_parity.py 참고)\n");
    return 2;
}
