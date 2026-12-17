// NNUE trainer (float, CPU, multithreaded). Reads "fen;score;result" files from `hemachess gen`,
// learns to predict  target = L * sigmoid(score / 400) + (1 - L) * result  (side to move's view),
// then writes quantised weights to src/nnue_weights.h (run from the project root).
// Usage: hemachess train <epochs> <files...>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include "nnue.h"

namespace {

constexpr int H = NNUE_HIDDEN, IN = NNUE_INPUTS;
constexpr float LAMBDA = 0.7f;   // weight of the search score vs the game result
constexpr float WMAX = 1.98f;    // weight clip, keeps quantised values inside int16 safely

struct Data {
    std::vector<uint16_t> feats;    // white-perspective feature indices
    std::vector<uint32_t> start;    // start[i]..start[i+1] are position i's features
    std::vector<uint8_t> stm;
    std::vector<float> target;
    size_t size() const { return stm.size(); }
};

int flip_feature(int f) {  // white-perspective index -> black-perspective index
    int group = f / 64, sq = f % 64;
    return (group < 6 ? group + 6 : group - 6) * 64 + (sq ^ 56);
}

bool parse_line(const std::string& line, Data& d) {
    size_t a = line.find(';'), b = line.find(';', a + 1);
    if (a == std::string::npos || b == std::string::npos) return false;
    const float score = std::stof(line.substr(a + 1, b - a - 1));
    const float result = std::stof(line.substr(b + 1));
    int sq = 56;
    size_t i = 0;
    const uint32_t first = uint32_t(d.feats.size());
    for (; i < a && line[i] != ' '; ++i) {
        char c = line[i];
        if (c == '/') sq -= 16;
        else if (c >= '1' && c <= '8') sq += c - '0';
        else {
            static const std::string P = "PNBRQKpnbrqk";
            size_t p = P.find(c);
            if (p == std::string::npos) return false;
            d.feats.push_back(uint16_t(p * 64 + sq));  // p < 6 white pieces: index (0+pt)*64+sq
            ++sq;
        }
    }
    const bool white = line[i + 1] == 'w';
    if (d.start.empty()) d.start.push_back(first);
    d.start.push_back(uint32_t(d.feats.size()));
    d.stm.push_back(white ? 0 : 1);
    const float s = white ? score : -score, r = white ? result : 1.0f - result;
    d.target.push_back(LAMBDA / (1.0f + std::exp(-s / NNUE_SCALE)) + (1.0f - LAMBDA) * r);
    return true;
}

struct Net {
    std::vector<float> w1 = std::vector<float>(IN * H), b1 = std::vector<float>(H), w2 = std::vector<float>(2 * H);
    float b2 = 0;
};

struct Grad {
    std::vector<float> w1 = std::vector<float>(IN * H, 0.f), b1 = std::vector<float>(H, 0.f),
                       w2 = std::vector<float>(2 * H, 0.f);
    float b2 = 0;
    double loss = 0;
    void clear() {
        std::fill(w1.begin(), w1.end(), 0.f);
        std::fill(b1.begin(), b1.end(), 0.f);
        std::fill(w2.begin(), w2.end(), 0.f);
        b2 = 0;
        loss = 0;
    }
};

// Forward (and backward if g != nullptr) for one position. Returns the squared error.
float run(const Net& n, const Data& d, size_t idx, Grad* g) {
    float acc[2][H];
    for (int i = 0; i < H; ++i) acc[0][i] = acc[1][i] = n.b1[i];
    const bool black = d.stm[idx];
    for (uint32_t k = d.start[idx]; k < d.start[idx + 1]; ++k) {
        const int fw = d.feats[k], fb = flip_feature(fw);
        const int fs = black ? fb : fw, fn = black ? fw : fb;  // stm / other perspective
        const float* ws = &n.w1[size_t(fs) * H];
        const float* wn = &n.w1[size_t(fn) * H];
        for (int i = 0; i < H; ++i) acc[0][i] += ws[i], acc[1][i] += wn[i];
    }
    float out = n.b2;
    for (int i = 0; i < H; ++i) {
        out += std::clamp(acc[0][i], 0.f, 1.f) * n.w2[i];
        out += std::clamp(acc[1][i], 0.f, 1.f) * n.w2[H + i];
    }
    const float pred = 1.0f / (1.0f + std::exp(-out));
    const float err = pred - d.target[idx];
    if (!g) return err * err;

    const float dout = 2.0f * err * pred * (1.0f - pred);
    g->b2 += dout;
    float da[2][H];
    for (int i = 0; i < H; ++i) {
        for (int s = 0; s < 2; ++s) {
            const float a = acc[s][i];
            g->w2[s * H + i] += dout * std::clamp(a, 0.f, 1.f);
            da[s][i] = (a > 0.f && a < 1.f) ? dout * n.w2[s * H + i] : 0.f;
        }
        g->b1[i] += da[0][i] + da[1][i];
    }
    for (uint32_t k = d.start[idx]; k < d.start[idx + 1]; ++k) {
        const int fw = d.feats[k], fb = flip_feature(fw);
        const int fs = black ? fb : fw, fn = black ? fw : fb;
        float* gs = &g->w1[size_t(fs) * H];
        float* gn = &g->w1[size_t(fn) * H];
        for (int i = 0; i < H; ++i) gs[i] += da[0][i], gn[i] += da[1][i];
    }
    return err * err;
}

struct Adam {
    std::vector<float> m, v;
    explicit Adam(size_t n) : m(n, 0.f), v(n, 0.f) {}
    void step(float* w, const float* g, size_t n, float lr, int t, float clip) {
        const float b1 = 0.9f, b2 = 0.999f;
        const float c1 = 1.0f - std::pow(b1, float(t)), c2 = 1.0f - std::pow(b2, float(t));
        for (size_t i = 0; i < n; ++i) {
            m[i] = b1 * m[i] + (1 - b1) * g[i];
            v[i] = b2 * v[i] + (1 - b2) * g[i] * g[i];
            w[i] -= lr * (m[i] / c1) / (std::sqrt(v[i] / c2) + 1e-8f);
            w[i] = std::clamp(w[i], -clip, clip);
        }
    }
};

void write_header(const Net& n, const char* path) {
    std::ofstream f(path);
    f << "// Generated by `hemachess train` (src/nnue_train.cpp). Do not edit.\n#pragma once\n"
      << "#include <cstdint>\n#define HAVE_NNUE 1\n";
    auto q = [](float x, int s) { return int(std::lround(std::clamp(x * s, -32767.f, 32767.f))); };
    f << "alignas(64) inline constexpr int16_t NNUE_L1W[" << IN * H << "] = {";
    for (size_t i = 0; i < n.w1.size(); ++i) f << (i % 32 ? "" : "\n") << q(n.w1[i], NNUE_QA) << ",";
    f << "};\nalignas(64) inline constexpr int16_t NNUE_L1B[" << H << "] = {";
    for (float x : n.b1) f << q(x, NNUE_QA) << ",";
    f << "};\ninline constexpr int16_t NNUE_L2W[" << 2 * H << "] = {";
    for (float x : n.w2) f << q(x, NNUE_QB) << ",";
    f << "};\ninline constexpr int32_t NNUE_L2B = " << std::lround(n.b2 * NNUE_QA * NNUE_QB) << ";\n";
}

}  // namespace

int run_nnue_train(int argc, char* argv[]) {
    const int epochs = std::stoi(argv[2]);
    Data d;
    for (int a = 3; a < argc; ++a) {
        std::ifstream in(argv[a]);
        std::string line;
        while (std::getline(in, line)) parse_line(line, d);
        std::cout << "loaded " << argv[a] << ", total " << d.size() << " positions" << std::endl;
    }
    if (d.size() < 1000) return 1;

    std::mt19937 rng(12345);
    std::vector<size_t> order(d.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::shuffle(order.begin(), order.end(), rng);
    const size_t n_valid = std::min<size_t>(d.size() / 100, 100000);
    std::vector<size_t> valid(order.begin(), order.begin() + n_valid);
    std::vector<size_t> train(order.begin() + n_valid, order.end());

    Net net;
    std::normal_distribution<float> init1(0.f, 0.15f), init2(0.f, 0.1f);
    for (float& w : net.w1) w = init1(rng);
    for (float& w : net.b1) w = 0.1f;
    for (float& w : net.w2) w = init2(rng);

    const int threads = std::max(1u, std::thread::hardware_concurrency());
    std::vector<Grad> grads(threads);
    Adam a_w1(net.w1.size()), a_b1(H), a_w2(2 * H), a_b2(1);
    const size_t batch = 16384;
    int t = 0;

    auto validate = [&] {
        double loss = 0;
        for (size_t i : valid) loss += run(net, d, i, nullptr);
        return loss / double(valid.size());
    };
    std::cout << "train " << train.size() << " valid " << valid.size() << " threads " << threads
              << " | start valid loss " << validate() << std::endl;

    for (int ep = 1; ep <= epochs; ++ep) {
        std::shuffle(train.begin(), train.end(), rng);
        const float lr = 0.001f * (ep > epochs * 3 / 4 ? 0.1f : ep > epochs / 2 ? 0.3f : 1.0f);
        double train_loss = 0;
        for (size_t b0 = 0; b0 + batch <= train.size(); b0 += batch) {
            std::vector<std::thread> pool;
            for (int th = 0; th < threads; ++th) {
                pool.emplace_back([&, th] {
                    Grad& g = grads[th];
                    g.clear();
                    for (size_t i = b0 + th; i < b0 + batch; i += threads) g.loss += run(net, d, train[i], &g);
                });
            }
            for (auto& p : pool) p.join();
            for (int th = 1; th < threads; ++th) {  // reduce into grads[0]
                for (size_t i = 0; i < grads[0].w1.size(); ++i) grads[0].w1[i] += grads[th].w1[i];
                for (int i = 0; i < H; ++i) grads[0].b1[i] += grads[th].b1[i];
                for (int i = 0; i < 2 * H; ++i) grads[0].w2[i] += grads[th].w2[i];
                grads[0].b2 += grads[th].b2;
                grads[0].loss += grads[th].loss;
            }
            train_loss += grads[0].loss;
            const float inv = 1.0f / float(batch);
            for (float& x : grads[0].w1) x *= inv;
            for (float& x : grads[0].b1) x *= inv;
            for (float& x : grads[0].w2) x *= inv;
            grads[0].b2 *= inv;
            ++t;
            a_w1.step(net.w1.data(), grads[0].w1.data(), net.w1.size(), lr, t, WMAX);
            a_b1.step(net.b1.data(), grads[0].b1.data(), H, lr, t, WMAX);
            a_w2.step(net.w2.data(), grads[0].w2.data(), 2 * H, lr, t, WMAX);
            a_b2.step(&net.b2, &grads[0].b2, 1, lr, t, 100.f);
        }
        std::cout << "epoch " << ep << " lr " << lr << " train " << train_loss / double(train.size())
                  << " valid " << validate() << std::endl;
        write_header(net, "src/nnue_weights.h");  // keep the latest net even if stopped early
    }
    std::cout << "wrote src/nnue_weights.h" << std::endl;
    return 0;
}
