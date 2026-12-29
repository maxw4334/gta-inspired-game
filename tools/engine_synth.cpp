// Works out the engine recordings in data/sounds/engine_*.ogg: every cylinder firing down real pipe lengths, through
// silencers to the tailpipe, with the intake and the noise of the metal. Not part of the game.
//   g++ -O2 -std=c++20 tools/engine_synth.cpp -o engine_synth && ./engine_synth outdir
// writes <kind>.f32 (mono, 44.1 kHz) and takes.txt; tools/engine_takes.py levels, encodes and writes the table.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <thread>
#include <vector>

constexpr double PI = 3.14159265358979, OS = 2, OUT = 44100, SR = OUT * OS;
struct Engine {
    const char* name;
    std::vector<double> fire;       // crank angle of each firing over a cycle of 720 degrees
    std::vector<int> bank;          // which exhaust manifold it goes to
    int banks;
    std::vector<double> primary;    // manifold pipe lengths, m
    double down, box, tail;         // from the collector to the silencer, the silencer, the tailpipe, m
    double boxArea, absorb;         // silencer: how much wider than the pipe, and how much its packing swallows
    double cross;                   // how much the two sides share (H-pipe)
    double idle, red;
    double tau;                     // blowdown time, s
    double rasp, intake, metal, knock, turb;
    double runner;                  // intake runner length, m
    double rough;                   // how uneven the idle is
    double far;                     // how loud the far tailpipe is next to the near one: apart, the two sides of a V8 burble
};
// The order is that of EngineKind in src/audio/audio.h.
const std::vector<Engine> ENGINES = {
    // family car: a small four, well silenced
    {"four", {0, 180, 360, 540}, {0, 0, 0, 0}, 1, {.42, .36, .37, .44}, 1.55, .46, .62, 7.5, .30, 0, 820, 6400, .00125, .55, .60, .55, 0, .55, .38, .09, 0},
    // cab: a tired V6 with a lot of miles on it
    {"cab", {0, 120, 240, 360, 480, 600}, {0, 1, 0, 1, 0, 1}, 2, {.46, .52, .38, .49, .41, .55}, 1.85, .55, .70, 7.0, .32, .20, 680, 5400, .0015, .45, .45, .75, 0, .50, .44, .13, .55},
    // big 4x4: a long straight six
    {"six", {0, 120, 240, 360, 480, 600}, {0, 0, 0, 1, 1, 1}, 2, {.40, .43, .34, .37, .45, .39}, 1.95, .60, .95, 8.5, .36, .50, 660, 5200, .0016, .45, .55, .45, 0, .50, .46, .08, .80},
    // muscle V8, crossplane: a firing every 90 degrees, but left right right left right left left right
    {"v8", {0, 90, 180, 270, 360, 450, 540, 630}, {0, 1, 1, 0, 1, 0, 0, 1}, 2, {.52, .58, .46, .61, .55, .49, .63, .50}, 1.45, .42, .75, 4.0, .15, .16, 700, 6300, .0017, 1.0, .50, .40, 0, .65, .40, .16, .40},
    // police V8: the same layout, tighter, evener and properly silenced
    {"cruiser", {0, 90, 180, 270, 360, 450, 540, 630}, {0, 1, 1, 0, 1, 0, 0, 1}, 2, {.42, .46, .40, .47, .44, .41, .48, .43}, 1.70, .62, .70, 7.5, .32, .42, 680, 6000, .0014, .55, .70, .40, 0, .55, .34, .07, .62},
    // pickup: a big slow V8, both sides into one long pipe
    {"truck", {0, 90, 180, 270, 360, 450, 540, 630}, {0, 1, 1, 0, 1, 0, 0, 1}, 2, {.62, .70, .55, .74, .66, .58, .76, .60}, 2.70, .80, 1.35, 7.0, .30, .45, 580, 4600, .0024, .50, .60, .60, 0, .50, .55, .13, .50},
    // sports, flat plane: the sides take turns
    {"sports", {0, 90, 180, 270, 360, 450, 540, 630}, {0, 1, 0, 1, 0, 1, 0, 1}, 2, {.44, .44, .46, .45, .43, .45, .46, .44}, .95, .34, .40, 3.6, .15, .30, 950, 8000, .0010, 1.0, .85, .50, 0, .65, .24, .06, .80},
    // delivery van: a small turbo diesel that rattles
    {"van", {0, 180, 360, 540}, {0, 0, 0, 0}, 1, {.34, .30, .31, .36}, 2.3, .65, .80, 8.5, .34, 0, 760, 4200, .0018, .35, .40, .95, .8, .45, .42, .06, 0},
    // armoured truck: a heavy diesel, slow, deep, with knock
    {"diesel", {0, 120, 240, 360, 480, 600}, {0, 0, 0, 0, 0, 0}, 1, {.58, .53, .49, .50, .54, .59}, 3.4, 1.0, 1.4, 8.0, .28, 0, 560, 2900, .0030, .40, .45, .90, 1.0, .45, .60, .05, 0},
};

struct Pipe { // two travelling waves; a little top is lost on the way
    std::vector<double> f, b; size_t p = 0; double len, lf = 0, lb = 0, keep, damp;
    void init(double metres, double c, double k, double d) { len = std::max(2.0, metres / c * SR); keep = k; damp = d; f.assign((size_t)len + 3, 0); b = f; p = 0; lf = lb = 0; }
    double at(const std::vector<double>& l) const { size_t n = l.size(), i = (size_t)len; double w = len - i; size_t a = (p + n - i) % n, c = (p + n - i - 1) % n; return l[a] * (1 - w) + l[c] * w; }
    double endF() { double x = at(f); lf += (x - lf) * damp; return lf * keep; }
    double endB() { double x = at(b); lb += (x - lb) * damp; return lb * keep; }
    void push(double inF, double inB) { f[p] = inF; b[p] = inB; p = (p + 1) % f.size(); }
};
struct Mode { double a1, a2, g, y1 = 0, y2 = 0; void init(double hz, double q, double gain) { double r = std::exp(-PI * hz / q / SR); a1 = 2 * r * std::cos(2 * PI * hz / SR); a2 = -r * r; g = gain * (1 - r); } double run(double x) { double y = g * x + a1 * y1 + a2 * y2; y2 = y1; y1 = y; return y; } };
struct LP { double y = 0; double run(double x, double hz) { y += (x - y) * (1 - std::exp(-2 * PI * hz / SR)); return y; } };

struct Take { double rpm; int cycles, frames; std::vector<float> on, off; };

std::vector<float> render(const Engine& e, double rpm, int cycles, int outFrames, bool load, uint32_t seed) {
    const int N = (int)(outFrames * OS), C = (int)e.fire.size();
    std::mt19937 rng(seed); std::normal_distribution<double> g;
    const double n = (rpm - e.idle) / (e.red - e.idle), rev = rpm / 6000.0;
    // everything random repeats after the loop, so its end runs into its beginning
    std::vector<double> hit(cycles * C), late(cycles * C), noise(N), noise2(N);
    std::vector<double> same(C), lateSame(C);
    for (auto& x : same) x = std::clamp(1 + g(rng) * (.20 + e.rough), .5, 1.5); // no two cylinders are quite alike
    for (auto& x : lateSame) x = g(rng) * 1.2;
    double wander = load ? .035 + .02 * (1 - n) : std::max(.10, e.rough * 1.6);
    double slow = 0;
    for (int i = 0; i < cycles * C; i++) {
        slow = slow * .8 + g(rng) * .6;
        hit[i] = same[i % C] * std::max(.05, 1 + wander * (g(rng) + .5 * slow));
        if (!load && n < .12 && g(rng) > 2.1) hit[i] *= .35;           // a lazy beat now and then at idle
        late[i] = lateSame[i % C] + g(rng) * (load ? .7 : 1.8);
    }
    for (auto& x : noise) x = g(rng);
    for (auto& x : noise2) x = g(rng);
    const double charge = load ? .82 + .18 * std::sin(std::min(1.0, n * 1.25) * PI * .5) : .13 + .10 * (1 - n) + .03 * n;
    const double cHot = load ? 610 : 520, cMid = load ? 540 : 470, cTail = load ? 470 : 420;

    std::vector<Pipe> prim(C), down(e.banks), box(e.banks), tail(e.banks), runner(C);
    for (int c = 0; c < C; c++) { prim[c].init(e.primary[c], cHot, .985, .80); runner[c].init(e.runner, 345, .97, .55); }
    for (int b = 0; b < e.banks; b++) { double s = b ? 1.045 : 1; down[b].init(e.down * s, cMid, .97, .62); box[b].init(e.box * s, cMid, 1 - e.absorb, .42); tail[b].init(e.tail * s, cTail, .97, .60); }
    std::vector<LP> refl(e.banks), turbLp(e.banks), turbLp2(e.banks), turbHp(e.banks);
    std::vector<double> prevOut(e.banks, 0);
    // block, sump and covers ringing
    std::vector<Mode> block(9); { static const double HZ[] = {310, 520, 790, 1130, 1620, 2240, 3050, 4300, 6100}; for (int i = 0; i < 9; i++) block[i].init(HZ[i] * (1 + .05 * g(rng)), 7 + i, 1.0 / (1 + .25 * i)); }
    LP plen, plen2, air1, air2;  double plenPrev = 0;
    const double step = rpm / 60 * 360 / SR, evo = 138, dur = 720.0 * cycles;
    std::vector<float> out(outFrames);
    std::vector<double> fir(63); { double s = 0; for (int i = 0; i < 63; i++) { double x = i - 31, w = .42 + .5 * std::cos(PI * x / 32) + .08 * std::cos(2 * PI * x / 32); fir[i] = (x == 0 ? .45 : std::sin(PI * .45 * x) / (PI * x)) * w; s += fir[i]; } for (auto& v : fir) v /= s; }
    std::vector<double> stem[3]; for (auto& s : stem) s.assign(N, 0);
    auto burst = [](double t, double rise, double tau) { return t <= 0 ? 0 : (1 - std::exp(-t / rise)) * std::exp(-t / tau); };
    for (int pass = 0; pass < 3; pass++)
        for (int i = 0; i < N; i++) {
            double ang = std::fmod(i * step, dur), nz = noise[i], nz2 = noise2[i], comb = 0, valves = 0, suckOut = 0;
            double in[8], exhaustEnd[8];
            for (int c = 0; c < C; c++) {
                double a = ang - e.fire[c]; int cyc = (int)std::floor(a / 720); a -= cyc * 720.0; int k = (((cyc % cycles) + cycles) % cycles) * C + c;
                double h = hit[k], sec = 1 / (6 * rpm), t = (a - evo - late[k]) * sec; // time since the valve opened
                double rise = .00016 + .00022 * (1 - charge), tau = e.tau * (.75 + .5 * charge);
                double blow = burst(t, rise, tau) * charge * h * 1.9;
                double push = a > 185 && a < 372 ? std::sin((a - 185) / 187 * PI) * (.20 + .55 * rev) * (.45 + .55 * charge) * h : 0;
                double open = a > evo && a < 385 ? 1 : 0;
                double src = blow * (1 + .10 * nz * (load ? 1.0 : .6)) + push;
                double back = prim[c].endB();
                in[c] = src + back * (open ? .35 : .88);
                exhaustEnd[c] = prim[c].endF();
                // combustion: pressure rising against the metal
                double tf = (a - 8 - late[k] * .5) * sec;
                comb += burst(tf, .00008, e.knock > 0 ? .0005 : .0009) * h * (.25 + .75 * charge) * (e.knock > 0 ? 1.0 + .8 * nz2 : .45 + .35 * nz2);
                for (double va : {evo, 372.0, 345.0, 575.0}) { double tv = (a - va) * sec; if (tv > 0 && tv < .004) valves += std::exp(-tv / .00035) * nz2 * (.5 + .5 * rev); }
                // intake: the piston draws, the runner answers
                double draw = a > 350 && a < 575 ? std::sin((a - 350) / 225 * PI) * (.35 + .9 * rev) * (load ? 1 : .10) : 0;
                double rb = runner[c].endB(), rf = runner[c].endF();
                bool io = a > 350 && a < 575;
                runner[c].push(-draw + rb * (io ? .5 : .92), -rf * .82);
                suckOut += rf * .5;
            }
            double sum = 0;
            double bankOut[2] = {0, 0};
            for (int b = 0; b < e.banks; b++) {
                // collector: the pipes meet, some goes on, some goes back up the others
                double Yp = 1, Ys = 2.1, s = 0, y = Ys; double db = down[b].endB();
                for (int c = 0; c < C; c++) if (e.bank[c] == b) { s += Yp * exhaustEnd[c]; y += Yp; }
                double pj = 2 * (s + Ys * db) / y;
                for (int c = 0; c < C; c++) if (e.bank[c] == b) prim[c].push(in[c], pj - exhaustEnd[c]);
                double df = pj - db;
                df = df + .10 * e.rasp * df * std::fabs(df) / (1 + .25 * std::fabs(df)); // strong waves steepen
                // silencer: a wide box between two narrow pipes
                double Yd = 1, Yb = e.boxArea; double e1 = down[b].endF(), bb = box[b].endB();
                double p1 = 2 * (Yd * e1 + Yb * bb) / (Yd + Yb);
                double e2 = box[b].endF(), tb = tail[b].endB();
                double p2 = 2 * (Yb * e2 + Yd * tb) / (Yd + Yb);
                double te = tail[b].endF(), r = -refl[b].run(te, 1900) * .84;
                bankOut[b] = te + r; // flow leaving the end
                down[b].push(df, p1 - e1); box[b].push(p1 - bb, p2 - e2); tail[b].push(p2 - tb, r);
            }
            if (e.banks == 2) { double m = (bankOut[0] + bankOut[1]) * .5; for (double& x : bankOut) x += (m - x) * e.cross; }
            for (int b = 0; b < e.banks; b++) {
                double u = bankOut[b], rad = (u - prevOut[b]) * SR / (2 * PI * 700); prevOut[b] = u;   // the open end favours the top
                double body = u * .80 + rad * .34;
                double hiss = turbLp2[b].run(turbLp[b].run(b ? nz2 : nz, 1700), 2600); hiss -= turbHp[b].run(hiss, 420);
                double flow = std::fabs(u); 
                sum += (b ? e.far : 1.0) * (body + hiss * e.turb * flow * (.35 + .65 * charge) * .9);
            }
            double pl = plen2.run(plen.run(suckOut, 700 + 900 * rev), 1500 + 900 * rev), inRad = (pl - plenPrev) * SR / (2 * PI * 900); plenPrev = pl;
            double hs = air1.run(nz2, 2600); hs -= air2.run(hs, 600);
            double intake = (pl * .5 + inRad * .5 + hs * std::fabs(pl) * .8) * e.intake * (load ? 1 : .35);
            double strike = comb * (.35 + e.knock * 1.8) + valves * .20 * (1 - .4 * e.knock), metal = 0; for (auto& m : block) metal += m.run(strike);
            if (pass < 2) continue;
            stem[0][i] = sum; stem[1][i] = intake; stem[2][i] = metal;
        }
    // mix the three by how loud each should be next to the exhaust, whatever level they came out at
    const double part[3] = {1, e.intake * (load ? .30 + .25 * n : .10), e.metal * (load ? .16 : .30 - .12 * n)};
    std::vector<double> whole(N, 0);
    for (int k = 0; k < 3; k++) {
        double mean = 0, p = 0; for (double x : stem[k]) mean += x; mean /= N;
        for (double x : stem[k]) p += (x - mean) * (x - mean);
        double g = part[k] / std::sqrt(p / N + 1e-20); for (int i = 0; i < N; i++) whole[i] += (stem[k][i] - mean) * g;
    }
    for (int i = 0; i < outFrames; i++) { double y = 0; for (int j = 0; j < 63; j++) y += fir[j] * whole[(size_t)(i * (int)OS + j - 31 + N) % N]; out[i] = (float)(y * .1); }
    return out;
}

int main(int argc, char** argv) {
    std::string dir = argc > 1 ? argv[1] : ".";
    FILE* table = std::fopen((dir + "/takes.txt").c_str(), "w");
    std::vector<std::vector<Take>> all(ENGINES.size());
    std::vector<std::thread> pool;
    for (size_t k = 0; k < ENGINES.size(); k++) {
        const Engine& e = ENGINES[k];
        int n = (int)std::ceil(std::log(e.red * 1.02 / e.idle) / std::log(1.235)) + 1;
        for (int i = 0; i < n; i++) {
            double rpm = e.idle * std::pow(e.red * 1.02 / e.idle, i / double(n - 1));
            Take t; t.cycles = std::max(8, (int)std::round((2.6 - 1.3 * i / (n - 1)) * rpm / 120));
            t.frames = (int)std::round(t.cycles * 120 / rpm * OUT); t.rpm = t.cycles * 120.0 * OUT / t.frames;
            all[k].push_back(t);
        }
    }
    std::vector<std::pair<int, int>> jobs; for (size_t k = 0; k < all.size(); k++) for (size_t i = 0; i < all[k].size(); i++) jobs.push_back({(int)k, (int)i});
    for (int w = 0; w < 4; w++) pool.emplace_back([&, w] { for (size_t j = w; j < jobs.size(); j += 4) { auto [k, i] = jobs[j]; Take& t = all[k][i]; t.on = render(ENGINES[k], t.rpm, t.cycles, t.frames, true, 100 * k + i); t.off = render(ENGINES[k], t.rpm, t.cycles, t.frames, false, 5000 + 100 * k + i); } });
    for (auto& t : pool) t.join();
    for (size_t k = 0; k < all.size(); k++) {
        FILE* f = std::fopen((dir + "/" + ENGINES[k].name + ".f32").c_str(), "wb");
        for (auto& t : all[k]) { std::fprintf(table, "%s %.4f %d %d\n", ENGINES[k].name, t.rpm, t.cycles, t.frames); std::fwrite(t.on.data(), 4, t.frames, f); std::fwrite(t.off.data(), 4, t.frames, f); }
        std::fclose(f);
    }
    std::fclose(table);
}
