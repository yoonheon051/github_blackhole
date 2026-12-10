// 화질 단계(scene/quality.*): 느리면 낮추고, 시간이 지나면 다시 올려 보는지 (리눅스에서 시간만 흉내 내서 시험)
#include <cstdio>
#include <clocale>
#include "common/log.h"
#include "scene/quality.h"
using namespace bh;
int fails = 0;
void Check(bool ok, const char* w) { std::printf("%s %s\n", ok ? "OK  " : "FAIL", w); fails += !ok; }
// work(t): 그 시각에 한 프레임 그리는 데 걸린 시간
template <class F> void Run(QualityManager& q, double from, double to, F work) {
    for (double t = from; t < to; t += 1.0 / 30) {
        gTestNow = t;
        q.Tick(t);
        q.ReportFrame(work(t), t);
    }
}
int main() {
    if (!std::setlocale(LC_ALL, "C.UTF-8")) std::setlocale(LC_ALL, "");   // 로그의 한글 (wchar_t → UTF-8)
    QualityManager q(false, 30);
    Run(q, 0, 10, [](double) { return 0.005; });
    Check(q.tier() == Tier::Full, "빠르면 기본");
    Run(q, 10, 20, [](double) { return 0.05; });   // 30fps 예산(33ms)을 넘음
    Check(q.tier() == Tier::Reduced, "계속 밀리면 낮춤");
    Run(q, 20, 70, [](double) { return 0.005; });
    Check(q.tier() == Tier::Reduced, "60초 전에는 그대로");
    Run(q, 70, 90, [](double) { return 0.005; });
    Check(q.tier() == Tier::Full, "60초 뒤 다시 올림");
    // 올리자마자 또 밀림 → 다시 낮추고 기다리는 시간 120초
    Run(q, 90, 100, [](double) { return 0.05; });
    Check(q.tier() == Tier::Reduced, "다시 밀리면 낮춤");
    Run(q, 100, 200, [](double) { return 0.005; });
    Check(q.tier() == Tier::Reduced, "너무 일렀으면 더 기다림 (120초)");
    Run(q, 200, 240, [](double) { return 0.005; });
    Check(q.tier() == Tier::Full, "120초 뒤 올림");
    // 정지 그림까지 내려간 뒤에도 (프레임 보고가 없어도) 돌아옴
    QualityManager s(false, 30);
    Run(s, 0, 10, [](double) { return 0.2; });   // 15fps 예산도 넘음
    Check(s.tier() == Tier::Static, "아주 느리면 정지 그림");
    for (double t = 10; t < 200; t += 0.25) { gTestNow = t; s.Tick(t); }
    Check(s.tier() == Tier::Full, "정지 그림에서도 시간이 지나면 돌아옴");
    // 전원 상태는 그대로 존중
    QualityManager b(false, 30);
    b.SetPower({true, false});
    Check(b.tier() == Tier::Reduced, "배터리면 낮춤");
    std::printf(fails ? "실패 %d\n" : "모두 통과\n", fails);
    return fails != 0;
}
