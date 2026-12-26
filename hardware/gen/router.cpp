// Двухслойный трассировщик по сетке: A* + согласование конфликтов (PathFinder).
// stdin: W H step clearance; N цепей (имя half_width); площадки "P net layer x y w h" (layer 0 верх,1 низ,2 обе);
// отверстия "H x y d"; запретные зоны "K x0 y0 x1 y1"; END.
// stdout: "T net layer x y x y ..." и "V net x y".
#include <cstdio>
#include <cstring>
#include <cmath>
#include <vector>
#include <queue>
#include <algorithm>
#include <string>
#include <functional>
#include <cstdint>
using namespace std;
struct Pad { int net, layer; double x, y, w, h; };
struct Net { string name; double hw; int cls; vector<int> pads; };
const int NC = 4;                       // классы запросов: 3 ширины дорожек и переходное отверстие
double CW[NC] = {0.125, 0.15, 0.2, 0.3};
const double EDGE = 0.3;
int GW, GH; double STEP, CLR;
vector<int> stat_[NC][2];               // -1 свободно, id цепи - только своя, -2 занято всем
vector<uint16_t> use_[NC][2];
vector<float> hist_[2];
static inline double rdist(double px, double py, const Pad& p) {
    double dx = max(fabs(px - p.x) - p.w / 2, 0.0), dy = max(fabs(py - p.y) - p.h / 2, 0.0);
    return hypot(dx, dy);
}
static void mark(int c, int l, int i, int owner) {
    int& v = stat_[c][l][i];
    if (owner < 0) v = -2; else if (v == -1) v = owner; else if (v != owner) v = -2;
}
static void rect_apply(double x0, double y0, double x1, double y1, const function<void(int,double,double)>& f) {
    int a = max(0, (int)floor(x0 / STEP)), b = min(GW - 1, (int)ceil(x1 / STEP));
    int c = max(0, (int)floor(y0 / STEP)), d = min(GH - 1, (int)ceil(y1 / STEP));
    for (int y = c; y <= d; y++) for (int x = a; x <= b; x++) f(y * GW + x, x * STEP, y * STEP);
}
struct Seg { vector<int> pts; };        // узлы: layer*GW*GH + idx
struct Route { vector<Seg> segs; vector<pair<int,int>> stamped; bool fail = false; }; // (класс*2+слой, idx)

int main() {
    double W, H; int nn;
    if (scanf("%lf %lf %lf %lf %d", &W, &H, &STEP, &CLR, &nn) != 5) return 1;
    vector<Net> nets(nn);
    for (auto& n : nets) { char s[64]; if (scanf("%63s %lf", s, &n.hw) != 2) return 1; n.name = s;
        n.cls = n.hw < 0.13 ? 0 : n.hw < 0.16 ? 1 : 2; }
    GW = (int)floor(W / STEP) + 1; GH = (int)floor(H / STEP) + 1;
    int N = GW * GH;
    for (int c = 0; c < NC; c++) for (int l = 0; l < 2; l++) { stat_[c][l].assign(N, -1); use_[c][l].assign(N, 0); }
    hist_[0].assign(N, 0); hist_[1].assign(N, 0);
    vector<Pad> pads; char t[8];
    while (scanf("%7s", t) == 1 && strcmp(t, "END")) {
        if (t[0] == 'P') { Pad p; if (scanf("%d %d %lf %lf %lf %lf", &p.net, &p.layer, &p.x, &p.y, &p.w, &p.h) != 6) return 1;
            if (p.net >= 0) nets[p.net].pads.push_back(pads.size());
            pads.push_back(p);
            for (int l = 0; l < 2; l++) { if (p.layer != 2 && p.layer != l) continue;
                for (int c = 0; c < NC; c++) { double r = CW[c] + CLR;
                    rect_apply(p.x - p.w/2 - r, p.y - p.h/2 - r, p.x + p.w/2 + r, p.y + p.h/2 + r, [&](int i, double x, double y) {
                        if (rdist(x, y, p) < r - 1e-6) mark(c, l, i, c == 3 ? -1 : p.net); }); } }
        } else if (t[0] == 'H') { double x, y, d; if (scanf("%lf %lf %lf", &x, &y, &d) != 3) return 1;
            for (int c = 0; c < NC; c++) { double r = d/2 + 0.2 + CW[c];
                rect_apply(x - r, y - r, x + r, y + r, [&](int i, double px, double py) {
                    if (hypot(px - x, py - y) < r) { mark(c, 0, i, -1); mark(c, 1, i, -1); } }); }
        } else if (t[0] == 'K') { double a, b, c2, d; if (scanf("%lf %lf %lf %lf", &a, &b, &c2, &d) != 4) return 1;
            for (int c = 0; c < NC; c++) rect_apply(a - CW[c], b - CW[c], c2 + CW[c], d + CW[c], [&](int i, double px, double py) {
                if (px > a - CW[c] && px < c2 + CW[c] && py > b - CW[c] && py < d + CW[c]) { mark(c, 0, i, -1); mark(c, 1, i, -1); } });
        }
    }
    for (int c = 0; c < NC; c++) for (int y = 0; y < GH; y++) for (int x = 0; x < GW; x++) {
        double m = EDGE + CW[c];
        if (x*STEP < m || y*STEP < m || x*STEP > W - m || y*STEP > H - m) { mark(c, 0, y*GW+x, -1); mark(c, 1, y*GW+x, -1); }
    }
    // порядок: сначала короткие цепи, земля в конце
    vector<int> order;
    vector<double> span(nn, 0);
    for (int i = 0; i < nn; i++) { if (nets[i].pads.size() < 2) continue; order.push_back(i);
        double a=1e9,b=1e9,c=-1e9,d=-1e9; for (int p : nets[i].pads) { a=min(a,pads[p].x); b=min(b,pads[p].y); c=max(c,pads[p].x); d=max(d,pads[p].y); }
        span[i] = (c-a)+(d-b) + (nets[i].name == "GND" ? 10000 : 0); }
    sort(order.begin(), order.end(), [&](int a, int b){ return span[a] < span[b]; });

    vector<float> g(2*N); vector<int> from(2*N); vector<int> seen(2*N, 0), closed(2*N, 0), tree(2*N, 0), tgt(2*N, 0);
    vector<int> mstamp[NC][2]; for (int c = 0; c < NC; c++) for (int l = 0; l < 2; l++) mstamp[c][l].assign(N, 0);
    int epoch = 0, tree_epoch = 0, st_epoch = 0;
    vector<Route> routes(nn);
    double pres = 0.6;
    auto pad_cells = [&](const Pad& p, double hw) {
        vector<int> out;
        double iw = max(p.layer == 2 ? p.w/2 * 0.62 : p.w/2 - hw * 0.6, 0.051), ih = max(p.layer == 2 ? p.h/2 * 0.62 : p.h/2 - hw * 0.6, 0.051);
        for (int l = 0; l < 2; l++) { if (p.layer != 2 && p.layer != l) continue;
            rect_apply(p.x - iw, p.y - ih, p.x + iw, p.y + ih, [&](int i, double x, double y) {
                if (fabs(x-p.x) <= iw + 1e-6 && fabs(y-p.y) <= ih + 1e-6) out.push_back(l*N + i); }); }
        return out;
    };
    const int DX[8] = {1,-1,0,0,1,1,-1,-1}, DY[8] = {0,0,1,-1,1,-1,1,-1};
    int best_bad = 1<<30;
    for (int it = 0; it < 60; it++) {
        int failed = 0;
        for (int ni : order) {
            Net& net = nets[ni]; Route& R = routes[ni];
            if (it > 0) {   // перекладываем только конфликтные
                bool bad = R.fail;
                for (auto& s : R.segs) for (size_t k = 0; k < s.pts.size() && !bad; k++) {
                    int l = s.pts[k] / N, i = s.pts[k] % N;
                    bool via = (k && s.pts[k-1] / N != l) || (k+1 < s.pts.size() && s.pts[k+1] / N != l);
                    // своя метка стоит в карте, поэтому конфликт - это счётчик > 1
                    if (use_[net.cls][l][i] > 1 || (via && (use_[3][0][i] > 1 || use_[3][1][i] > 1))) bad = true;
                }
                if (!bad) continue;
            }
            for (auto& s : R.stamped) use_[s.first/2][s.first%2][s.second]--;
            R = Route();
            tree_epoch++;
            vector<int> treecells;
            vector<char> done(net.pads.size(), 0);
            auto add_tree = [&](int node){ if (tree[node] != tree_epoch) { tree[node] = tree_epoch; treecells.push_back(node); } };
            for (int c : pad_cells(pads[net.pads[0]], net.hw)) add_tree(c);
            done[0] = 1;
            for (size_t step = 1; step < net.pads.size(); step++) {
                epoch++;
                vector<pair<double,double>> centers;
                for (size_t k = 0; k < net.pads.size(); k++) if (!done[k]) {
                    for (int c : pad_cells(pads[net.pads[k]], net.hw)) tgt[c] = epoch;
                    centers.push_back({pads[net.pads[k]].x / STEP, pads[net.pads[k]].y / STEP}); }
                auto heur = [&](int idx) { double x = idx % GW, y = idx / GW, m = 1e18;
                    for (auto& c : centers) { double dx = fabs(x-c.first), dy = fabs(y-c.second);
                        m = min(m, max(dx,dy) + 0.4142*min(dx,dy)); } return max(0.0, m - 12) * 1.02; };
                typedef pair<float,int> Q;
                priority_queue<Q, vector<Q>, greater<Q>> q;
                for (int c : treecells) { g[c] = 0; seen[c] = epoch; from[c] = -1; q.push({(float)heur(c%N), c}); }
                int found = -1;
                while (!q.empty()) {
                    int u = q.top().second; q.pop();
                    if (closed[u] == epoch) continue; closed[u] = epoch;
                    if (tgt[u] == epoch) { found = u; break; }
                    int l = u / N, i = u % N, x = i % GW, y = i / GW;
                    for (int d = 0; d < 9; d++) {
                        int v, vl = l, vi; double cost;
                        if (d < 8) { int nx = x+DX[d], ny = y+DY[d]; if (nx<0||ny<0||nx>=GW||ny>=GH) continue;
                            vi = ny*GW+nx; cost = d < 4 ? 1.0 : 1.4142;
                            int s = stat_[net.cls][vl][vi]; if (s != -1 && s != ni) continue;
                        } else { vl = 1 - l; vi = i; cost = 14;
                            if (stat_[3][0][i] != -1 || stat_[3][1][i] != -1) continue; }
                        v = vl*N + vi;
                        if (closed[v] == epoch) continue;
                        int occ = use_[net.cls][vl][vi];
                        if (d == 8) occ = use_[3][0][i] + use_[3][1][i];
                        float ng = g[u] + cost * (1 + hist_[vl][vi]) * (1 + pres * occ);
                        if (seen[v] != epoch || ng < g[v]) { seen[v] = epoch; g[v] = ng; from[v] = u; q.push({ng + (float)heur(vi), v}); }
                    }
                }
                if (found < 0) { R.fail = true; if (it == 59) for (size_t k = 0; k < net.pads.size(); k++) if (!done[k]) fprintf(stderr, "FAIL %s pad %.2f %.2f cells %zu\n", net.name.c_str(), pads[net.pads[k]].x, pads[net.pads[k]].y, pad_cells(pads[net.pads[k]], net.hw).size()); break; }
                Seg s; for (int u = found; u >= 0; u = from[u]) { s.pts.push_back(u); if (tree[u] == tree_epoch) break; }
                reverse(s.pts.begin(), s.pts.end());
                for (int u : s.pts) add_tree(u);
                R.segs.push_back(s);
                // отметить все площадки, до которых дотянулось дерево
                for (size_t k = 0; k < net.pads.size(); k++) if (!done[k]) {
                    auto cells = pad_cells(pads[net.pads[k]], net.hw);
                    for (int c : cells) if (tree[c] == tree_epoch) { done[k] = 1; break; }
                    if (done[k]) for (int c : cells) add_tree(c);
                }
                for (int c : treecells) tgt[c] = 0;
                size_t left = 0; for (char d : done) left += !d;
                if (!left) break;
            }
            if (R.fail) failed++;
            // нанести метки
            st_epoch++;
            auto stamp = [&](int l, int i, double half) {
                double px = (i % GW) * STEP, py = (i / GW) * STEP;
                for (int c = 0; c < NC; c++) { double r = half + CW[c] + CLR;
                    rect_apply(px-r, py-r, px+r, py+r, [&](int j, double x, double y) {
                        if (hypot(x-px, y-py) < r - 1e-6 && mstamp[c][l][j] != st_epoch) {
                            mstamp[c][l][j] = st_epoch; use_[c][l][j]++; R.stamped.push_back({c*2+l, j}); } }); }
            };
            // сначала переходные (радиус больше), потом дорожки
            for (auto& s : R.segs) for (size_t k = 1; k < s.pts.size(); k++) if (s.pts[k]/N != s.pts[k-1]/N) {
                stamp(0, s.pts[k]%N, 0.3); stamp(1, s.pts[k]%N, 0.3); }
            for (auto& s : R.segs) for (int u : s.pts) stamp(u/N, u%N, net.hw);
        }
        // подсчёт конфликтов и история
        int bad = 0;
        for (int ni : order) { Net& net = nets[ni];
            for (auto& s : routes[ni].segs) for (size_t k = 0; k < s.pts.size(); k++) {
                int l = s.pts[k] / N, i = s.pts[k] % N;
                bool via = (k && s.pts[k-1] / N != l) || (k+1 < s.pts.size() && s.pts[k+1] / N != l);
                if (use_[net.cls][l][i] > 1 || (via && (use_[3][0][i] > 1 || use_[3][1][i] > 1))) {
                    bad++;
                    for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++) {
                        int j = i + dy*GW + dx; if (j >= 0 && j < N) hist_[l][j] += 0.25; }
                }
            } }
        fprintf(stderr, "iter %d conflicts %d failed %d\n", it, bad, failed);
        if (!bad && !failed) { best_bad = 0; break; }
        best_bad = bad + failed * 1000;
        pres *= 1.45; if (pres > 60) pres = 60;
    }
    for (int ni : order) for (auto& s : routes[ni].segs) {
        size_t a = 0;
        for (size_t k = 1; k <= s.pts.size(); k++) {
            if (k == s.pts.size() || s.pts[k]/N != s.pts[a]/N) {
                // ломаная одного слоя, убираем лишние точки на прямых
                if (k - a > 1) {
                    printf("T %d %d", ni, s.pts[a]/N);
                    for (size_t m = a; m < k; m++) {
                        if (m > a && m+1 < k && s.pts[m]-s.pts[m-1] == s.pts[m+1]-s.pts[m]) continue;
                        int i = s.pts[m] % N; printf(" %.3f %.3f", (i%GW)*STEP, (i/GW)*STEP); }
                    printf("\n");
                }
                if (k < s.pts.size()) { int i = s.pts[k] % N; printf("V %d %.3f %.3f\n", ni, (i%GW)*STEP, (i/GW)*STEP); a = k; }
            }
        }
    }
    fprintf(stderr, "RESULT %d\n", best_bad);
    return best_bad ? 2 : 0;
}
