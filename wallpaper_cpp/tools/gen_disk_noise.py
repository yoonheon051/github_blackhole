"""render.py 의 원반 무늬 노이즈를 C++ 헤더로 뽑음 → C++ 판 원반 무늬가 Python 판과 똑같아짐

render.py _disk_textures 는 numpy 난수(default_rng(11), (23))로 흰 노이즈를 만든 뒤 아주 낮은 주파수만 남김.
그 '남은 주파수 성분'만 저장하면 (|반지름 주파수| ≤ 40, |각도 주파수| ≤ 20) C++ 에서 같은 무늬를 다시 만들 수 있음.
render.py 의 무늬 부분(TEX_R, TEX_P, 시드, field 의 sr·sp)을 바꾸면 이 스크립트를 다시 돌릴 것.

  python wallpaper_cpp/tools/gen_disk_noise.py
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "_lib"))
sys.path.insert(0, ROOT)

import numpy as np  # noqa: E402

import render  # noqa: E402

KR, KP = 40, 20                      # 남길 주파수 범위 (그 밖은 필터가 1e-10 아래라 버려도 같음)
FIELDS = ((8.0, 4.0), (4.0, 3.0))    # render.py field(sr, sp): streak, clump 순서
SEEDS = (11, 23)
OUT = os.path.join(HERE, "..", "src", "physics", "disk_noise_data.h")


def main():
    R, P = render.TEX_R, render.TEX_P
    kr = np.fft.fftfreq(R)[:, None] * R
    kp = np.fft.fftfreq(P)[None, :] * P
    rows = np.r_[0:KR + 1, R - KR:R]     # 0..40, -40..-1
    cols = np.r_[0:KP + 1, P - KP:P]
    vals = []
    for seed in SEEDS:
        rng = np.random.default_rng(seed)
        for sr, sp in FIELDS:            # render.py 와 같은 순서로 난수를 뽑음
            F = np.fft.fft2(rng.standard_normal((R, P))) * np.exp(-(kr / sr) ** 2 - (kp / sp) ** 2)
            vals.append(F[np.ix_(rows, cols)])
    nr, nc = len(rows), len(cols)
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write("// 자동 생성: wallpaper_cpp/tools/gen_disk_noise.py (render.py 원반 무늬 노이즈의 낮은 주파수 성분)\n")
        f.write("// [시드 2][field 2][반지름 주파수 %d][각도 주파수 %d][실수·허수]\n#pragma once\n\n" % (nr, nc))
        f.write("namespace bh::phys::noise {\n")
        f.write(f"constexpr int KR = {KR}, KP = {KP}, NR = {nr}, NC = {nc};\n")
        f.write(f"constexpr float kSpectrum[2 * 2 * NR * NC * 2] = {{\n")
        flat = np.stack(vals).reshape(-1)
        parts = np.stack([flat.real, flat.imag], 1).reshape(-1).astype(np.float32)
        for i in range(0, len(parts), 8):
            f.write("    " + ", ".join(f"{v:.8e}f" for v in parts[i:i + 8]) + ",\n")
        f.write("};\n}  // namespace bh::phys::noise\n")
    print("저장:", os.path.abspath(OUT), f"({len(parts)} 값)")


if __name__ == "__main__":
    main()
