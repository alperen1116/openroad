// OpenRoad - sentezlenmis motor sesi (4 silindir, 4 zamanli)
#pragma once
#include <cmath>
#include <cstdlib>
struct EngineSynth {
    float dc2 = 0.2f, lp3 = 0, dc = 0.2f, cp = 0, lp1 = 0, lp2 = 0, nz1 = 0, nz2 = 0, hp = 0, tick = 0, wob = 0, wph = 0;
    static float rnd() { return (float)(rand() & 0xffff) / 32768.f - 1.f; }
    // rpm: 0..1, thr: 0..1  -> tek ornek
    float next(float rpm, float thr) {
        const float SR = 44100.f, PI2 = 6.2831853f;
        wph += 0.9f / SR; if (wph > 1) wph -= 1;
        wob = 0.012f * sinf(PI2 * wph * 3.f) * (1.f - rpm);          // rolantide hafif dalgalanma
        float revHz = (14.f + rpm * 66.f) * (1.f + wob);              // ~840 .. 4900 devir/dk
        cp += revHz / SR; if (cp >= 2.f) cp -= 2.f;                   // 4 zamanli: 2 devirde bir cevrim
        float fp = cp * 2.f;                                          // 4 silindir: devirde 2 atesleme
        float f1 = fp - floorf(fp);                                   // 0..1 atesleme fazi
        float p = 0.5f + 0.5f * cosf(PI2 * f1);
        float pulse = p * p * p;                                      // keskin atesleme darbesi
        int cyl = (int)floorf(fp) & 3;
        static const float cylGain[4] = { 1.00f, 0.90f, 0.96f, 0.86f }; // silindirler birebir esit degil
        float body = pulse * cylGain[cyl];
        float sub = (0.5f + 0.5f * cosf(PI2 * cp * 0.5f)); sub *= sub * 0.28f;   // yari frekans: devir basina bir dongu
        float x = (body + sub) * (0.30f + 0.70f * thr);
        // egzoz: iki kutuplu alcak gecirgen
        float fc = 380.f + rpm * 900.f + thr * 600.f;
        float a = 1.f - expf(-PI2 * fc / SR);
        lp1 += (x - lp1) * a; lp2 += (lp1 - lp2) * a;
        dc += (lp2 - dc) * 0.002f; float exhaust = (lp2 - dc) * 2.6f;
        float a3 = 1.f - expf(-PI2 * 1100.f / SR); lp3 += (x - lp3) * a3; dc2 += (lp3 - dc2) * 0.002f;
        exhaust += (lp3 - dc2) * 1.3f;   // orta tonlar: kucuk hoparlorlerde de duyulsun
        // emis (hava) sesi
        float r = rnd();
        nz1 += (r - nz1) * 0.18f; nz2 += (nz1 - nz2) * 0.18f;
        float intake = (nz1 - nz2) * 1.4f * thr * (0.4f + rpm);
        // mekanik tikirti: atesleme ritmiyle modulasyonlu yuksek frekans
        hp += (r - hp) * 0.55f; float tk = (r - hp);
        tick = pulse * 0.6f + tick * 0.3f;
        float clat = tk * tick * 0.022f * (0.4f + rpm);
        float s = exhaust * (0.62f + 0.25f * thr) + intake * 0.10f + clat;
        return tanhf(s * 1.7f) * 0.50f;
    }
};
