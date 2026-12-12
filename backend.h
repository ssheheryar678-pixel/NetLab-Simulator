// NetLab BACKEND: network model, algorithms, protocols and commands.
// Plain C++17 with no Windows code. Included once, by main.cpp (the frontend).
#pragma once
#include <set>
#include <algorithm>
#include <climits>
#include <cmath>
#include <fstream>
#include <map>
#include <functional>
#include <queue>
#include <string>
#include <sstream>
#include <vector>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <utility>
using std::string; using std::vector; using std::to_string;

inline bool sameText(const string& a, const string& b) {   // case-insensitive compare
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++) if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i])) return false;
    return true;
}

// ===== 1. Graph =====
struct Router { int x, y; bool up; int type; int tint; std::string label; std::set<std::string> deny; };   // type: 0 router, 1 switch, 2 PC, 3 server; tint: custom colour
struct Link   { int a, b, cost; bool up; std::string ipa, ipb; int kind; int num; };   // kind: 0 auto, 1 straight, 2 crossover   // empty address = automatic
struct Edge   { int to, cost; };
vector<Router> R;
vector<Link> L;

// Adjacency list of the links that are currently working
bool usable(const Link& l);
vector<vector<Edge>> adjacency() {
    vector<vector<Edge>> g(R.size());
    for (auto& l : L)
        if (usable(l)) {
            g[l.a].push_back({l.b, l.cost});
            g[l.b].push_back({l.a, l.cost});
        }
    return g;
}
void numberCables() {
    int top = 0; for (auto& l : L) top = std::max(top, l.num);
    for (auto& l : L) if (!l.num) l.num = ++top;
}
string cidr(int k, int dev) {
    numberCables();
    const string& own = L[k].a == dev ? L[k].ipa : L[k].ipb;
    if (!own.empty()) return own;
    int other = L[k].a == dev ? L[k].b : L[k].a;
    if (R[other].type != 1) return "10.0." + to_string((L[k].num - 1) % 256) + (L[k].a == dev ? ".1/30" : ".2/30");
    // Behind a switch: every device on the same switched segment shares one /24
    vector<int> segment{other}; int root = other;
    for (size_t i = 0; i < segment.size(); i++)
        for (auto& l : L)
            for (int end : {l.a, l.b}) {
                int next = end == l.a ? l.b : l.a;
                if (end == segment[i] && R[next].type == 1 && std::find(segment.begin(), segment.end(), next) == segment.end()) {
                    segment.push_back(next); root = std::min(root, next);
                }
            }
    return "10.1." + to_string(root) + "." + to_string((L[k].num - 1) % 250 + 1) + "/24";
}
bool parseCidr(const string& s, unsigned& addr, int& len) {
    unsigned a, b, c, d; int n; char extra;
    if (sscanf(s.c_str(), "%u.%u.%u.%u/%d%c", &a, &b, &c, &d, &n, &extra) != 5) return false;
    if (a < 1 || a > 223 || b > 255 || c > 255 || d > 255 || n < 8 || n > 30) return false;
    addr = a << 24 | b << 16 | c << 8 | d; len = n;
    unsigned host = addr & (0xFFFFFFFFu >> n);
    return host != 0 && host != (0xFFFFFFFFu >> n);
}
// Like devices need a crossover cable, unlike devices a straight one (switch ports are wired the opposite way)
int needed(const Link& l) { return (R[l.a].type == 1) == (R[l.b].type == 1) ? 2 : 1; }
bool wrongCable(const Link& l) { return l.kind != 0 && l.kind != needed(l); }
bool usable(const Link& l) {
    if (wrongCable(l)) return false;
    if (!l.up || !R[l.a].up || !R[l.b].up) return false;
    if (R[l.a].type == 1 || R[l.b].type == 1) return true;        // switch ports need no address
    int k = (int)(&l - L.data()); unsigned x, y; int n, m;
    return parseCidr(cidr(k, l.a), x, n) && parseCidr(cidr(k, l.b), y, m) && n == m && x != y && (x >> (32 - n)) == (y >> (32 - n));
}
string name(int i) { if (!R[i].label.empty()) return R[i].label;
    const char* p[] = {"R", "SW", "PC", "SRV"}; return p[R[i].type] + to_string(i + 1); }
// Simplified addressing: routers and PCs get one address, switches work at layer 2
string ifip(int k, int dev) { string c = cidr(k, dev); return c.substr(0, c.find('/')); }
string ip(int i) {
    for (int k = 0; k < (int)L.size(); k++)
        if (R[i].type != 1 && (L[k].a == i || L[k].b == i)) return ifip(k, i);
    return "-";
}
vector<string> logs;
void say(const string& s) {
    std::istringstream in(s); string one;
    while (std::getline(in, one)) { logs.push_back(one); if (logs.size() > 200) logs.erase(logs.begin()); }
}
struct Snap { vector<Router> r; vector<Link> l; };
vector<Snap> history;
std::map<int, std::map<string,int>> macTable;      // switch -> (MAC -> port's cable)
std::map<int, std::map<string,string>> arpTable;   // device -> (IP -> MAC)
void flush() { macTable.clear(); arpTable.clear(); }
void clearOspf();
void numberCables(); void clearAnalysis();
void remember() { clearAnalysis(); numberCables(); clearOspf(); flush(); history.push_back({R, L}); if (history.size() > 50) history.erase(history.begin()); }

// ===== 2. Algorithms =====
struct Result { vector<int> dist, parent, order; };
Result dijkstra(int s) {
    auto g = adjacency();
    Result r{vector<int>(R.size(), INT_MAX), vector<int>(R.size(), -1), {}};
    typedef std::pair<int,int> P;                       // (distance, router)
    std::priority_queue<P, vector<P>, std::greater<P>> pq;
    r.dist[s] = 0; pq.push({0, s});
    while (!pq.empty()) {
        P top = pq.top(); pq.pop();
        int d = top.first, u = top.second;
        if (d > r.dist[u]) continue;                    // old queue entry
        r.order.push_back(u);
        if (R[u].type >= 2 && u != s) continue;          // PCs never forward traffic
        for (auto e : g[u])
            if (d + e.cost < r.dist[e.to]) {
                r.dist[e.to] = d + e.cost;
                r.parent[e.to] = u;
                pq.push({r.dist[e.to], e.to});
            }
    }
    return r;
}
vector<int> pathTo(const Result& r, int t) {
    vector<int> p;
    if (r.dist[t] == INT_MAX) return p;
    for (int v = t; v != -1; v = r.parent[v]) p.push_back(v);
    std::reverse(p.begin(), p.end());
    return p;
}
vector<int> bfs(int s) {
    auto g = adjacency();
    vector<int> order{s}; vector<bool> seen(R.size()); seen[s] = true;
    std::queue<int> q; q.push(s);
    while (!q.empty()) {
        int u = q.front(); q.pop();
        for (auto e : g[u])
            if (!seen[e.to]) { seen[e.to] = true; q.push(e.to); order.push_back(e.to); }
    }
    return order;
}
void dfs(int u, const vector<vector<Edge>>& g, vector<bool>& seen, vector<int>& order) {
    seen[u] = true; order.push_back(u);
    for (auto e : g[u]) if (!seen[e.to]) dfs(e.to, g, seen, order);
}

// ===== 3. Simulator state =====
string file = "netlab.txt";
bool paused = false; double speed = 1; int sent = 0, delivered = 0, dropped = 0;
int cableKind = 0, tour = -1; void startOspf();
int src = -1, dst = -1, sel = -1, addType = 0;
vector<int> scan;                 // visiting order being animated
int scanShown = 0, tick = 0;
bool flying = false; int at = -1, nxt = -1; double t = 0; int travelled = 0;
string msg = "Shift+click a source, Ctrl+click a destination.", trail;

void stopAll() { flying = false; scan.clear(); scanShown = 0; trail.clear(); }

void demo() {
    stopAll(); src = 0; dst = 6; sel = -1;
    R = {{60,300,1,2},{190,300,1,0},{330,140,1,0},{330,460,1,0},{480,300,1,0},{590,300,1,1},{700,300,1,2}};
    L = {{0,1,1,1},{1,2,4,1},{1,3,2,1},{2,3,1,1},{2,4,5,1},{3,4,8,1},{4,5,1,1},{5,6,1,1}};
    msg = "Demo loaded. Press Send packet or type: ping PC1 PC7";
}
void save() {
    std::ofstream f(file.c_str());
    f << R.size() << '\n';
    for (auto& r : R) {
        f << r.x << ' ' << r.y << ' ' << r.up << ' ' << r.type << ' ' << r.tint << ' ' << (r.label.empty() ? "-" : r.label) << ' ';
        for (auto& d : r.deny) f << d << ',';
        f << "-\n";
    }
    f << L.size() << '\n';
    for (auto& l : L) f << l.a << ' ' << l.b << ' ' << l.cost << ' ' << l.up << ' ' << (l.ipa.empty() ? "-" : l.ipa) << ' ' << (l.ipb.empty() ? "-" : l.ipb) << ' ' << l.kind << ' ' << l.num << '\n';
    msg = f ? "Saved to netlab.txt" : "Could not save.";
}
void load() {
    std::ifstream f(file.c_str());
    size_t n = 0, m = 0;
    if (!(f >> n) || n > 500) { msg = "No valid netlab.txt found."; return; }
    vector<Router> r(n);
    for (auto& x : r) {
        f >> x.x >> x.y >> x.up >> x.type;
        if (f.peek() == ' ') f >> x.tint;
        if (f.peek() == ' ') {
            string rules, one; f >> x.label >> rules; if (x.label == "-") x.label.clear();
            std::istringstream list(rules);
            while (std::getline(list, one, ',')) if (one != "-") x.deny.insert(one);
        }
        if (!f || x.type < 0 || x.type > 3) { msg = "netlab.txt is damaged."; return; }
    }
    f >> m;
    if (!f || m > 5000) { msg = "netlab.txt is damaged."; return; }
    vector<Link> l(m);
    for (auto& x : l) {
        f >> x.a >> x.b >> x.cost >> x.up >> x.ipa >> x.ipb;
        if (x.ipa == "-") x.ipa.clear();
        if (x.ipb == "-") x.ipb.clear();
        if (f.peek() == ' ') f >> x.kind;
        if (f.peek() == ' ') f >> x.num;
        if (!f || x.a < 0 || x.b < 0 || x.a >= (int)n || x.b >= (int)n || x.cost < 1) {
            msg = "netlab.txt is damaged."; return;
        }
    }
    stopAll(); R = r; L = l; src = dst = sel = -1; msg = "Network loaded.";
}
void removeRouter(int k) {
    stopAll();
    R.erase(R.begin() + k);
    L.erase(std::remove_if(L.begin(), L.end(), [k](const Link& l){ return l.a == k || l.b == k; }), L.end());
    for (auto& l : L) { if (l.a > k) l.a--; if (l.b > k) l.b--; }
    src = dst = sel = -1; msg = "Router deleted. Names were renumbered.";
}
void clearAnalysis();
void command(int c) {
    clearAnalysis();
    if (c == 13) { startOspf(); return; }
    if (c == 14) { tour = 0; return; }
    if (c == 12) { cableKind = (cableKind + 1) % 3; msg = string("New cables: ") + (cableKind == 0 ? "automatic type" : cableKind == 1 ? "straight-through" : "crossover"); return; }
    if (c == 10) {
        if (history.empty()) { msg = "Nothing to undo."; return; }
        stopAll(); flush(); R = history.back().r; L = history.back().l; history.pop_back();
        sel = -1; if (src >= (int)R.size()) src = -1;
        if (dst >= (int)R.size()) dst = -1;
        msg = "Undone."; return;
    }
    if (c == 11) {
        if (src < 0 || dst < 0 || !R[src].up) { msg = "Set a working source and destination first."; return; }
        Result t = dijkstra(src); vector<int> p = pathTo(t, dst);
        say("traceroute " + name(src) + " -> " + name(dst));
        for (size_t h = 1; h < p.size(); h++)
            for (int k = 0; k < (int)L.size(); k++)
                if ((L[k].a == p[h] && L[k].b == p[h-1]) || (L[k].b == p[h] && L[k].a == p[h-1]))
                    say("  " + to_string(h) + "   " + name(p[h]) + "   " + (R[p[h]].type == 1 ? string("(layer 2)") : ifip(k, p[h])) + "   " + to_string(t.dist[p[h]]) + " ms");
        msg = p.empty() ? "Destination unreachable." : "Trace complete."; return;
    }
    if (c == 4 || c == 6 || c == 7 || c == 9) remember();
    if (c == 8) { addType = (addType + 1) % 4; return; }
    if (c == 9) { if (sel >= 0) removeRouter(sel); else msg = "Click a device first."; return; }
    if (c == 4) { demo(); return; }
    if (c == 5) { save(); return; }
    if (c == 6) { load(); return; }
    if (c == 7) { stopAll(); R.clear(); L.clear(); src = dst = sel = -1; msg = "Click to add devices."; return; }
    stopAll();
    if (src < 0 || !R[src].up) { msg = "Pick a working source (Shift+click)."; return; }
    if (c == 0) {                                        // send packet
        if (dst < 0 || !R[dst].up) { msg = "Pick a working destination (Ctrl+click)."; return; }
        sent++; paused = false; flying = true; at = src; nxt = -1; t = 0; travelled = 0; trail = name(src);
        msg = "Packet in flight. Try cutting a link!";
    } else if (c == 1) { scan = dijkstra(src).order; msg = "Dijkstra settles: "; }
    else if (c == 2)   { scan = bfs(src); msg = "BFS visits: "; }
    else {
        vector<bool> seen(R.size()); vector<int> o;
        dfs(src, adjacency(), seen, o); scan = o; msg = "DFS visits: ";
    }
}
string mac(int k, int dev) {
    char b[24]; snprintf(b, sizeof b, "02:00:00:00:%02X:%02X", k & 255, L[k].a == dev ? 1 : 2); return b;
}
int cable(int a, int b) {
    for (int k = 0; k < (int)L.size(); k++) if ((L[k].a == a && L[k].b == b) || (L[k].a == b && L[k].b == a)) return k;
    return -1;
}
// Layer 2: before leaving a PC or router, find the next PC/router (through any switches) and ARP for it
bool resolve(const vector<int>& p) {
    size_t e = 1;
    while (e + 1 < p.size() && R[p[e]].type == 1) e++;
    int from = p[0], to = p[e], out = cable(from, p[1]), in = cable(p[e-1], to);
    if (R[to].type == 1) return true;
    unsigned x, y; int n, m;
    if (!parseCidr(cidr(out, from), x, n) || !parseCidr(cidr(in, to), y, m) || n != m || (x >> (32 - n)) != (y >> (32 - n))) return false;
    for (size_t i = 1; i < e; i++) {
        macTable[p[i]][mac(out, from)] = cable(p[i-1], p[i]);
        macTable[p[i]][mac(in, to)] = cable(p[i], p[i+1]);
    }
    if (!arpTable[from].count(ifip(in, to))) {
        say("ARP  " + name(from) + " broadcasts: who has " + ifip(in, to) + "?");
        say("ARP  " + name(to) + " replies: " + mac(in, to));
        arpTable[from][ifip(in, to)] = mac(in, to);
        arpTable[to][ifip(out, from)] = mac(out, from);
    }
    return true;
}

void step() {
    if (paused) return;
    if (scanShown < (int)scan.size() && ++tick % 18 == 0)
        msg += name(scan[scanShown++]) + " ";
    if (!flying) return;
    if (R[at].type == 0 && R[at].deny.count(name(src))) { flying = false; dropped++; msg = "Blocked by rule on " + name(at) + ": traffic from " + name(src) + " denied"; return; }
    if (at == dst) { flying = false; delivered++; msg = "Reply from " + ip(dst) + ": one-way " + to_string(travelled) + " ms, round trip " + to_string(2 * travelled) + " ms"; return; }
    // Re-route from the current router, so failures take effect mid-journey
    if (nxt < 0) {
        vector<int> p = pathTo(dijkstra(at), dst);
        if (p.size() < 2) { flying = false; dropped++; msg = "Packet dropped: no route from " + name(at); return; }
        if (R[at].type != 1 && !resolve(p)) { flying = false; dropped++; msg = "Packet dropped: subnet mismatch across switch after " + name(at); return; }
        nxt = p[1]; t = 0;
    }
    for (auto& l : L)
        if ((l.a == at && l.b == nxt) || (l.b == at && l.a == nxt)) {
            if (!usable(l)) { msg = "Link failed! Rerouting from " + name(at); nxt = -1; return; }
            t += 0.025 * speed;
            if (t >= 1) { travelled += l.cost; at = nxt; nxt = -1; trail += " > " + name(at); }
            return;
        }
    nxt = -1;
}

// ===== OSPF-style link-state exchange =====
std::map<int, std::set<int>> lsdb;      // router -> cables it knows about
int rounds = 0, wave = 0; bool flooding = false;
void startOspf() {
    lsdb.clear(); rounds = 0; wave = 0; flooding = true;
    for (int i = 0; i < (int)R.size(); i++)
        if (R[i].type == 0 && R[i].up)
            for (int k = 0; k < (int)L.size(); k++)
                if ((L[k].a == i || L[k].b == i) && usable(L[k])) lsdb[i].insert(k);
    say("OSPF: each router starts with only its own links.");
}
void ospfStep() {
    if (!flooding || ++wave < 45) return;
    wave = 0; auto next = lsdb; bool changed = false;
    for (auto& l : L)
        if (usable(l) && R[l.a].type == 0 && R[l.b].type == 0) {
            next[l.a].insert(lsdb[l.b].begin(), lsdb[l.b].end());
            next[l.b].insert(lsdb[l.a].begin(), lsdb[l.a].end());
        }
    for (auto& e : next) if (e.second.size() != lsdb[e.first].size()) changed = true;
    lsdb = next;
    if (!changed) { flooding = false; say("OSPF converged after " + to_string(rounds) + " rounds."); return; }
    string line = "OSPF round " + to_string(++rounds) + ":";
    for (auto& e : lsdb) line += "  " + name(e.first) + "=" + to_string(e.second.size());
    say(line);
}

void clearOspf() { lsdb.clear(); flooding = false; }

// ===== Rename and blocking rules =====
int findDevice(const string& s);
void renameDevice(int i, const string& to) {
    if (to.empty() || to.size() > 8 || to == "-" || to.find_first_of(" ,") != string::npos) { msg = "Name: 1 to 8 characters, no spaces or commas."; return; }
    int other = findDevice(to);
    if (other >= 0 && other != i) { msg = "That name is already used."; return; }
    string old = name(i); remember(); R[i].label = to;
    for (auto& d : R) if (d.deny.erase(old)) d.deny.insert(to);
    msg = old + " renamed to " + to;
}
void setRule(int router, int from, bool block) {
    if (router < 0 || from < 0 || R[router].type != 0 || router == from) { msg = "Rules go on a router: deny <router> <source>"; return; }
    remember();
    if (block) R[router].deny.insert(name(from)); else R[router].deny.erase(name(from));
    msg = name(router) + (block ? " now blocks " : " now allows ") + "traffic from " + name(from);
}

// ===== Network analysis =====
std::set<int> markLinks, markNodes;          // highlighted results
string cardTitle; vector<string> card;       // results card shown over the workspace

void clearAnalysis() { markLinks.clear(); markNodes.clear(); card.clear(); cardTitle.clear(); }
void showCard(const string& title, const vector<string>& lines) {
    cardTitle = title; card = lines; say("--- " + title + " ---");
    for (auto& l : lines) say(l);
}

// Disjoint set (union-find) with path compression, used by Kruskal
int findRoot(vector<int>& parent, int x) { return parent[x] == x ? x : parent[x] = findRoot(parent, parent[x]); }

// Kruskal: cheapest set of cables that still connects everything
void minimumSpanningTree() {
    vector<std::pair<int,int>> edges;                     // (cost, cable)
    for (int k = 0; k < (int)L.size(); k++) if (usable(L[k])) edges.push_back({L[k].cost, k});
    std::sort(edges.begin(), edges.end());
    vector<int> parent(R.size());
    for (int i = 0; i < (int)R.size(); i++) parent[i] = i;
    int total = 0, spare = 0;
    for (auto& e : edges) {
        int a = findRoot(parent, L[e.second].a), b = findRoot(parent, L[e.second].b);
        if (a == b) { spare++; continue; }                // would form a loop
        parent[a] = b; total += e.first; markLinks.insert(e.second);
    }
    showCard("Minimum spanning tree (Kruskal)", {
        "Cables needed: " + to_string(markLinks.size()), "Total latency: " + to_string(total) + " ms",
        "Redundant cables: " + to_string(spare), "Highlighted in pink."});
}

// Tarjan: cables (bridges) and devices (cut points) whose failure splits the network
void visitWeak(int u, int via, const vector<vector<std::pair<int,int>>>& g, vector<int>& seen, vector<int>& low, int& clock) {
    seen[u] = low[u] = ++clock; int children = 0;
    for (auto& e : g[u]) {
        int v = e.first, k = e.second;
        if (k == via) continue;
        if (seen[v]) { low[u] = std::min(low[u], seen[v]); continue; }
        children++; visitWeak(v, k, g, seen, low, clock);
        low[u] = std::min(low[u], low[v]);
        if (low[v] > seen[u]) markLinks.insert(k);
        if (via >= 0 && low[v] >= seen[u]) markNodes.insert(u);
    }
    if (via < 0 && children > 1) markNodes.insert(u);
}
void weakPoints() {
    vector<vector<std::pair<int,int>>> g(R.size());
    for (int k = 0; k < (int)L.size(); k++)
        if (usable(L[k])) { g[L[k].a].push_back({L[k].b, k}); g[L[k].b].push_back({L[k].a, k}); }
    vector<int> seen(R.size()), low(R.size()); int clock = 0;
    for (int i = 0; i < (int)R.size(); i++) if (!seen[i]) visitWeak(i, -1, g, seen, low, clock);
    vector<string> out{"Single cables that split the network: " + to_string(markLinks.size())};
    string names; for (int i : markNodes) names += name(i) + " ";
    out.push_back("Critical devices: " + (names.empty() ? string("none") : names));
    out.push_back(markLinks.empty() && markNodes.empty() ? "No single point of failure." : "Add a second path around the pink items.");
    showCard("Single points of failure (Tarjan)", out);
}

// Best route that survives the loss of any one cable on the main route
void backupRoute() {
    if (src < 0 || dst < 0) { showCard("Backup route", {"Set a source and destination first."}); return; }
    Result main_ = dijkstra(src); vector<int> path = pathTo(main_, dst);
    if (path.size() < 2) { showCard("Backup route", {"There is no route at all."}); return; }
    vector<string> out{"Main route: " + to_string(main_.dist[dst]) + " ms"};
    int worst = 0;
    for (size_t h = 1; h < path.size(); h++) {
        int k = cable(path[h-1], path[h]);
        L[k].up = false;                                   // try the network without this cable
        Result r = dijkstra(src); vector<int> other = pathTo(r, dst);
        L[k].up = true;
        string label = "Without " + name(path[h-1]) + "-" + name(path[h]) + ": ";
        if (other.empty()) out.push_back(label + "NO ROUTE");
        else {
            out.push_back(label + to_string(r.dist[dst]) + " ms");
            if (r.dist[dst] >= worst) {
                worst = r.dist[dst]; markLinks.clear();
                for (size_t i = 1; i < other.size(); i++) markLinks.insert(cable(other[i-1], other[i]));
            }
        }
    }
    out.push_back("Pink: the worst-case backup route.");
    showCard("Backup routes", out);
}

// Connectivity test between every pair of end hosts, including blocking rules
void pingAll() {
    vector<string> out; int ok = 0, total = 0;
    for (int a = 0; a < (int)R.size(); a++) {
        if (R[a].type < 2) continue;
        Result r = dijkstra(a);
        for (int b = 0; b < (int)R.size(); b++) {
            if (b == a || R[b].type < 2) continue;
            total++;
            vector<int> p = pathTo(r, b); string why = p.empty() ? "no route" : "";
            for (int v : p) if (R[v].type == 0 && R[v].deny.count(name(a))) why = "blocked by " + name(v);
            if (!R[a].up) why = "source is off";
            if (why.empty()) ok++;
            if (out.size() < 12) out.push_back(name(a) + " to " + name(b) + ": " + (why.empty() ? to_string(r.dist[b]) + " ms" : why));
        }
    }
    out.insert(out.begin(), to_string(ok) + " of " + to_string(total) + " host pairs can communicate");
    showCard("Ping all hosts", out);
}

// Same shortest paths computed two ways, with the work each one does
void compareAlgorithms() {
    if (src < 0) { showCard("Compare algorithms", {"Set a source first."}); return; }
    auto g = adjacency();
    vector<int> dist(R.size(), INT_MAX); dist[src] = 0;
    int passes = 0, checks = 0; bool changed = true;
    while (changed && passes < (int)R.size()) {            // Bellman-Ford
        changed = false; passes++;
        for (int u = 0; u < (int)R.size(); u++) {
            if (dist[u] == INT_MAX || (R[u].type >= 2 && u != src)) continue;
            for (auto& e : g[u]) {
                checks++;
                if (dist[u] + e.cost < dist[e.to]) { dist[e.to] = dist[u] + e.cost; changed = true; }
            }
        }
    }
    Result d = dijkstra(src);
    int dchecks = 0; for (int u : d.order) if (R[u].type < 2 || u == src) dchecks += (int)g[u].size();
    showCard("Dijkstra vs Bellman-Ford", {
        "Source: " + name(src),
        "Dijkstra: " + to_string(dchecks) + " edge checks, O((V+E) log V)",
        "Bellman-Ford: " + to_string(checks) + " edge checks in " + to_string(passes) + " passes, O(VE)",
        string("Same distances: ") + (dist == d.dist ? "yes" : "no")});
}

void analyse(int which) {
    stopAll(); clearAnalysis();
    void (*tools[])() = {minimumSpanningTree, weakPoints, backupRoute, pingAll, compareAlgorithms};
    tools[which]();
}

// ===== Command line =====
string tables(int i) {
    string o;
    if (R[i].type == 1) {
        for (auto& e : macTable[i]) if (e.second >= 0 && e.second < (int)L.size())
            o += e.first + "  learned from " + name(L[e.second].a == i ? L[e.second].b : L[e.second].a) + "\n";
        return "MAC table\n" + (o.empty() ? string("(empty: send a packet through this switch)") : o);
    }
    for (auto& e : arpTable[i]) o += e.first + "  is at  " + e.second + "\n";
    return "ARP table\n" + (o.empty() ? string("(empty: send a packet first)") : o);
}
int findDevice(const string& s) {
    for (int i = 0; i < (int)R.size(); i++)
        if (sameText(s, name(i))) return i;
    for (int k = 0; k < (int)L.size(); k++)
        for (int d : {L[k].a, L[k].b}) if (R[d].type != 1 && s == ifip(k, d)) return d;
    return -1;
}
void run(const string& text) {
    std::istringstream in(text); string a, b, c, d;
    in >> a >> b >> c >> d;
    auto show = [](const string& s, const string& title) {
        say("--- " + title + " ---");
        std::istringstream lines(s); string one;
        while (std::getline(lines, one)) say(one);
    };
    say("> " + text);
    const char* tools[] = {"mst", "weak", "backup", "pingall", "compare"};
    for (int i = 0; i < 5; i++) if (a == tools[i]) { analyse(i); return; }
    if (a == "ospf") startOspf();
    else if (a == "rename") { int x = findDevice(b); if (x < 0) msg = "Usage: rename OLD NEW"; else renameDevice(x, c); }
    else if (a == "deny" || a == "permit") setRule(findDevice(b), findDevice(c), a == "deny");
    else if (a == "cable") {
        int x = findDevice(b), y = findDevice(c), k = x < 0 || y < 0 ? -1 : cable(x, y);
        if (k < 0 || (d != "straight" && d != "cross" && d != "auto")) { msg = "Usage: cable A B straight|cross|auto"; return; }
        remember(); L[k].kind = d == "auto" ? 0 : d == "straight" ? 1 : 2;
        msg = "Cable " + name(x) + " - " + name(y) + (usable(L[k]) ? " is up." : " is down" + string(wrongCable(L[k]) ? ": wrong cable type." : "."));
    }
    else if (a == "clear" && b == "arp") { flush(); msg = "ARP and MAC tables cleared."; }
    else if (a == "clear") logs.clear();
    else if (a == "show" && (b == "arp" || b == "mac-table")) {
        int x = findDevice(c);
        if (x < 0 || (b == "mac-table") != (R[x].type == 1)) { msg = "Usage: show arp <PC or router> | show mac-table <switch>"; return; }
        say("> " + text); say(tables(x));
    }
    else if (a == "undo") command(10);
    else if (a == "traceroute") {
        int x = findDevice(b), y = findDevice(c);
        if (x < 0 || y < 0) { msg = "Usage: traceroute A B"; return; }
        src = x; dst = y; command(11);
    } else if (a == "connect" || a == "disconnect") {
        int x = findDevice(b), y = findDevice(c), cost = atoi(d.c_str()), k = -1;
        for (int i = 0; i < (int)L.size(); i++) if ((L[i].a == x && L[i].b == y) || (L[i].a == y && L[i].b == x)) k = i;
        if (x < 0 || y < 0 || x == y) { msg = "Usage: connect A B cost | disconnect A B"; return; }
        stopAll(); remember();
        if (a == "disconnect") { if (k >= 0) L.erase(L.begin() + k); }
        else if (k >= 0) remember(), L[k].cost = std::max(1, std::min(99, cost));
        else L.push_back({x, y, std::max(1, std::min(99, cost)), true, "", "", cableKind});
        msg = "Cabling updated.";
    } else if (a == "show" && b == "ip" && c == "int") {
        int x = findDevice(d), n = 0; string out;
        if (x < 0 || R[x].type == 1) { msg = "Usage: show ip int <PC or router>"; return; }
        for (int k = 0; k < (int)L.size(); k++) if (L[k].a == x || L[k].b == x)
            out += "eth" + to_string(n++) + "   " + ifip(k, x) + cidr(k, x).substr(cidr(k, x).find('/')) + "   to " + name(L[k].a == x ? L[k].b : L[k].a) + (usable(L[k]) ? "   up" : "   down") + "\n";
        show(out, name(x) + " interfaces");
    } else if (a == "ping") {
        int x = findDevice(b), y = findDevice(c);
        if (x < 0 || y < 0 || R[x].type == 1 || R[y].type == 1) { msg = "Usage: ping <PC or router> <PC or router>"; return; }
        src = x; dst = y; command(0);
    } else if (a == "show" && b == "ip" && c == "route") {
        int x = findDevice(d);
        if (x < 0 || !R[x].up) { msg = "Usage: show ip route <working device>"; return; }
        Result r = dijkstra(x); string out = "Destination    Next hop    Cost\n";
        for (int i = 0; i < (int)R.size(); i++) {
            if (i == x || R[i].type == 1) continue;
            vector<int> p = pathTo(r, i);
            out += ip(i) + "    " + (p.size() < 2 ? "unreachable" : name(p[1]) + "    " + to_string(r.dist[i])) + "\n";
        }
        show(out, name(x) + " routing table");
    } else if (a == "show" && b == "devices") {
        string out;
        for (int i = 0; i < (int)R.size(); i++) out += name(i) + "    " + ip(i) + (R[i].up ? "    up" : "    down") + "\n";
        show(out, "Devices");
    } else if (a == "shutdown" || (a == "no" && b == "shutdown")) {
        int x = findDevice(a == "no" ? c : b);
        if (x < 0) { msg = "No such device."; return; }
        remember(); R[x].up = a == "no"; msg = name(x) + (R[x].up ? " is up." : " is down.");
    } else msg = "Commands: ping, traceroute, connect, disconnect, show devices, show ip route, show ip int, shutdown, undo, clear";
}

