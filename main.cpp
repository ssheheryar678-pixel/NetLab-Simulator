// NetLab FRONTEND: windows, drawing and input (C++17, Win32 GDI, no external libraries)
// Build: windres app.rc app.o && g++ main.cpp app.o -o NetLabSimulator.exe -std=c++17 -mwindows -lgdi32 -lgdiplus -lcomdlg32 -static
#include <windows.h>
#include <set>
#include <windowsx.h>
#include <commdlg.h>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <climits>
#include <cmath>
#include <fstream>
#include <map>
#include <set>
#include <functional>
#include <queue>
#include <string>
#include <sstream>
#include <vector>

#include "backend.h"

HWND cli;
bool light = false; int hover = -1;

// ===== 4. Drawing =====
using namespace Gdiplus;
const int MAPW = 780, H = 520, PANEL = 340, CON = 130, TOTAL = H + CON;
const char* BTN[16] = {"Send packet","Show Dijkstra","Show BFS","Show DFS","Demo network","Save","Load","Clear","Add: Router","Delete device","Undo","Traceroute","Cable: Auto","OSPF exchange","Guide","Analyse"};
RECT btnRect(int i) {
    if (i == 14) return {MAPW - 132, 16, MAPW - 20, 44};
    if (i == 15) return {MAPW - 260, 16, MAPW - 144, 44};              // Analyse button              // Guide button in the header
    //              index:  0    1   2   3    4    5    6    7    8    9   10   11   12  13
    static const int col_[] = {0, 0, 1, 0, 0, 1, 0, 1, 0, 0, 1, 1, 1, 1};
    static const int row_[] = {24, 55, 55, 86, 211, 211, 242, 242, 133, 164, 164, 24, 133, 86};
    int x = MAPW + 15 + col_[i] * 158, y = row_[i];
    return {x, y, x + 150, y + 28};
}
Color col(int hex, int a = 255) {
    static const int swap[][2] = {{0x0F172A,0xF8FAFC},{0x1E293B,0xE2E8F0},{0x020617,0xFFFFFF},{0x334155,0xCBD5E1},
        {0xE2E8F0,0x0F172A},{0xF8FAFC,0x0F172A},{0xCBD5E1,0x1E293B},{0x94A3B8,0x475569},{0x64748B,0x475569},
        {0x4ADE80,0x15803D},{0x22D3EE,0x0369A1},{0xFDE047,0xB45309}};
    if (light) for (auto& p : swap) if (p[0] == hex) { hex = p[1]; break; }
    return Color(a, (hex >> 16) & 255, (hex >> 8) & 255, hex & 255); }
void box(Graphics& g, REAL x, REAL y, REAL w, REAL h, int fillc, int edge, REAL rad = 8) {
    GraphicsPath p; REAL d = rad * 2;
    p.AddArc(x, y, d, d, 180, 90); p.AddArc(x+w-d, y, d, d, 270, 90);
    p.AddArc(x+w-d, y+h-d, d, d, 0, 90); p.AddArc(x, y+h-d, d, d, 90, 90); p.CloseFigure();
    SolidBrush b(col(fillc)); g.FillPath(&b, &p);
    Pen pen(col(edge), 1.5f); g.DrawPath(&pen, &p);
}
void text(Graphics& g, REAL x, REAL y, const string& s, int c = 0xE2E8F0, REAL size = 12, bool centre = false, const wchar_t* face = L"Segoe UI") {
    std::wstring w(s.begin(), s.end());
    FontFamily want(face), tahoma(L"Tahoma");               // fall back if a font is missing
    Font f(want.IsAvailable() ? &want : &tahoma, size, FontStyleRegular, UnitPixel); SolidBrush b(col(c));
    StringFormat fmt; if (centre) fmt.SetAlignment(StringAlignmentCenter);
    g.DrawString(w.c_str(), -1, &f, PointF(x, y), &fmt, &b);
}
// Original icon set: a coloured tile with a white symbol for each device type
void deviceIcon(Graphics& g, int type, REAL x, REAL y, int c, int edge) {
    SolidBrush glow(col(c, 45)), shadow(Color(80, 0, 0, 0));
    g.FillEllipse(&shadow, x-22, y+17, 48.0f, 13.0f); g.FillEllipse(&glow, x-31, y-31, 62.0f, 62.0f);
    box(g, x-24, y-24, 48, 48, c, edge, type == 0 ? 22 : 9);
    LinearGradientBrush shine(PointF(x, y-25), PointF(x, y+25), Color(70,255,255,255), Color(0,255,255,255));
    g.FillEllipse(&shine, x-19, y-22, 38.0f, 22.0f);
    Pen w(Color(255, 255, 255, 255), 2); SolidBrush f(Color(255, 255, 255, 255));
    if (type == 0) {                    // router: a hub joined to three neighbours
        const REAL p[3][2] = {{-12,-12}, {12,-12}, {0,-18}};
        for (auto& q : p) { g.DrawLine(&w, x, y-5, x+q[0], y+q[1]); g.FillEllipse(&f, x+q[0]-3, y+q[1]-3, 6.0f, 6.0f); }
        g.FillEllipse(&f, x-5, y-10, 10.0f, 10.0f);
    } else if (type == 1) {             // switch: two rows of ports
        for (int k = 0; k < 8; k++) g.FillRectangle(&f, x-16 + 9*(k%4), y-16 + 10*(k/4), 6.0f, 6.0f);
    } else if (type == 2) {             // PC: screen and stand
        g.DrawRectangle(&w, x-13, y-18, 26.0f, 16.0f); g.DrawLine(&w, x, y-2, x, y+3); g.DrawLine(&w, x-8, y+4, x+8, y+4);
    } else {                            // server: stacked drives
        for (int k = 0; k < 3; k++) { g.DrawRectangle(&w, x-14, y-19 + 8*k, 28.0f, 6.0f); g.FillEllipse(&f, x+7, y-18 + 8*k, 4.0f, 4.0f); }
    }
}
// Button symbols as strokes on a 14 x 14 grid ('|' starts a new stroke)
const char* GLYPH[16] = {"0,1 14,7 0,13 3,7 0,1", "1,12 5,3 9,9 13,2", "7,1 7,6|1,12 1,6 13,6 13,12", "2,1 2,13 12,13|2,7 8,7",
    "1,7 7,1 13,7|3,6 3,13 11,13 11,6", "2,2 12,2 12,12 2,12 2,2|5,2 5,6 9,6 9,2", "1,3 5,3 7,5 13,5 13,12 1,12 1,3", "2,2 12,12|12,2 2,12",
    "7,1 7,13|1,7 13,7", "2,4 12,4|4,4 4,13 10,13 10,4|5,1 9,1", "5,2 1,6 5,10|1,6 10,6 13,9 13,12", "1,13 5,7 9,9 13,1|9,1 13,1 13,5", "1,13 1,9 5,9 5,13 1,13|9,1 9,5 13,5 13,1 9,1|3,9 11,5", "7,7 2,2|7,7 12,2|7,7 7,13|1,2 3,2|11,2 13,2", "4,4 7,1 10,4 7,8 7,9|7,12 7,13", "1,13 1,8|5,13 5,3|9,13 9,6|13,13 13,1"};
void glyph(Graphics& g, int i, REAL x, REAL y) {
    Pen pen(col(i == 0 ? 0xFFFFFF : 0x22D3EE), 1.8f);
    std::istringstream strokes(GLYPH[i]); string stroke;
    while (std::getline(strokes, stroke, '|')) {
        std::istringstream in(stroke); float px, py; char comma; vector<PointF> pts;
        while (in >> px >> comma >> py) pts.push_back(PointF(x + px, y + py));
        g.DrawLines(&pen, pts.data(), (int)pts.size());
    }
}
// ===== App logo: four linked nodes forming an "N" =====
int splash = 90, hoverButton = -1;
void logo(Graphics& g, REAL x, REAL y, REAL size) {
    REAL u = size / 100.0f;
    GraphicsPath tile; REAL d = 44*u;
    tile.AddArc(x, y, d, d, 180, 90); tile.AddArc(x+size-d, y, d, d, 270, 90);
    tile.AddArc(x+size-d, y+size-d, d, d, 0, 90); tile.AddArc(x, y+size-d, d, d, 90, 90); tile.CloseFigure();
    LinearGradientBrush blue(PointF(x, y - 1), PointF(x, y + size + 1), Color(255,37,99,235), Color(255,6,182,212));
    g.FillPath(&blue, &tile);
    PointF p[4] = {{x+28*u, y+73*u}, {x+28*u, y+27*u}, {x+72*u, y+73*u}, {x+72*u, y+27*u}};
    Pen wire(Color(255,255,255,255), 8*u); wire.SetLineJoin(LineJoinRound); g.DrawLines(&wire, p, 4);
    SolidBrush white(Color(255,255,255,255)), gold(Color(255,250,204,21));
    for (auto& n : p) g.FillEllipse(&white, n.X - 9*u, n.Y - 9*u, 18*u, 18*u);
    g.FillEllipse(&gold, p[3].X - 4*u, p[3].Y - 4*u, 8*u, 8*u);
}
// ===== Guided tour for new users =====
struct Tip { int x, y, w, h, cx, cy; const char *title, *body; };
const Tip TIPS[] = {
    {8, 60, 764, 455, 190, 180, "1. The workspace", "Click empty space to add a device and drag to move it.\nClick one device, then another, to cable them.\nRight-click anything for a menu of actions."},
    {788, 4, 324, 108, 420, 40, "2. Simulate", "Shift+click a source and Ctrl+click a destination.\nThen press Send packet or Traceroute.\nDijkstra, BFS, DFS and OSPF show their steps."},
    {788, 113, 324, 75, 420, 130, "3. Build", "Choose the device and cable type here.\nA wrong cable stays down.\nUndo reverses your last change."},
    {788, 191, 324, 82, 420, 210, "4. Project", "Demo loads a ready network.\nSave and Load keep your own work."},
    {8, 520, 764, 156, 190, 300, "5. Console and commands", "Events appear here. Type in the white box below,\nfor example: ping PC1 PC7"},
    {788, 276, 324, 370, 420, 330, "6. Live information", "Route, latency, routing table and device details.\nDouble-click a device to set its IP address."}};
RECT tourNext() { const Tip& t = TIPS[tour]; return {t.cx + 254, t.cy + 112, t.cx + 344, t.cy + 140}; }
RECT tourSkip() { const Tip& t = TIPS[tour]; return {t.cx + 16, t.cy + 112, t.cx + 106, t.cy + 140}; }
void endTour() { tour = -1; std::ofstream("netlab.seen") << 1; }
void drawTour(Graphics& g) {
    const Tip& t = TIPS[tour];
    Region outside(Rect(0, 0, MAPW + PANEL, TOTAL)); outside.Exclude(Rect(t.x, t.y, t.w, t.h));
    SolidBrush dim(Color(175, 2, 6, 23)); g.FillRegion(&dim, &outside);
    Pen ring(Color(255, 34, 211, 238), 3); g.DrawRectangle(&ring, t.x, t.y, t.w, t.h);
    box(g, (REAL)t.cx, (REAL)t.cy, 360, 152, 0x1E293B, 0x22D3EE, 12);
    text(g, t.cx + 16.0f, t.cy + 12.0f, t.title, 0xF8FAFC, 16);
    text(g, t.cx + 16.0f, t.cy + 42.0f, t.body, 0xCBD5E1, 12);
    RECT n = tourNext(), k = tourSkip();
    box(g, (REAL)n.left, (REAL)n.top, 90, 28, 0x2563EB, 0x475569); box(g, (REAL)k.left, (REAL)k.top, 90, 28, 0x334155, 0x475569);
    text(g, n.left + 45.0f, n.top + 5.0f, tour == 5 ? "Finish" : "Next", 0xF8FAFC, 13, true);
    text(g, k.left + 45.0f, k.top + 5.0f, "Skip", 0xF8FAFC, 13, true);
}
void paint(HDC dc) {
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    g.Clear(col(0x0F172A));
    LinearGradientBrush sky(PointF(0, 0), PointF(0, (REAL)H), col(0x1E293B), col(0x0F172A));
    g.FillRectangle(&sky, 0, 0, MAPW, H);
    SolidBrush grid(col(0x1E293B));
    for (int x = 20; x < MAPW; x += 20) for (int y = 20; y < H; y += 20) g.FillRectangle(&grid, x, y, 2, 2);

    Result r; vector<int> path;
    if (src >= 0 && R[src].up) { r = dijkstra(src); if (dst >= 0) path = pathTo(r, dst); }
    for (auto& l : L) {
        bool ok = usable(l), best = false;
        for (size_t i = 1; i < path.size(); i++)
            if ((path[i-1] == l.a && path[i] == l.b) || (path[i-1] == l.b && path[i] == l.a)) best = true;
        Point a(R[l.a].x, R[l.a].y), b(R[l.b].x, R[l.b].y);
        if (best) { Pen glow(col(0x22D3EE, 60), 11); g.DrawLine(&glow, a, b); }
        int k = (int)(&l - L.data());
        if (markLinks.count(k)) { Pen pink(Color(150, 244, 114, 182), 12); g.DrawLine(&pink, a, b); }
        Pen p(col(!ok ? 0xF87171 : best ? 0x22D3EE : 0x475569), best ? 3.5f : 2);
        int type = l.kind ? l.kind : needed(l);
        if (!ok) p.SetDashStyle(DashStyleDash); else if (type == 2) p.SetDashStyle(DashStyleDashDot);
        g.DrawLine(&p, a, b);
        SolidBrush port(col(ok ? 0x4ADE80 : 0xF87171));
        double len = std::hypot(b.X - a.X, b.Y - a.Y), f = len > 0 ? 36 / len : 0;
        for (double u : {f, 1 - f})
            g.FillEllipse(&port, (REAL)(a.X + (b.X - a.X)*u - 4), (REAL)(a.Y + (b.Y - a.Y)*u - 4), 8.0f, 8.0f);
        REAL mx = (a.X + b.X) / 2.0f, my = (a.Y + b.Y) / 2.0f;
        box(g, mx - 30, my - 10, 60, 20, 0x0F172A, ok ? 0x334155 : 0xF87171, 6);
        text(g, mx, my - 8, ok ? string(type == 2 ? "X " : "S ") + to_string(l.cost) + " ms" : wrongCable(l) ? "wrong" : "down", ok ? 0xCBD5E1 : 0xF87171, 11, true);
    }
    for (int i = 0; i < (int)R.size(); i++) {
        bool seen = std::find(scan.begin(), scan.begin() + scanShown, i) != scan.begin() + scanShown;
        int c = !R[i].up ? 0xB91C1C : seen ? 0x7C3AED : i == src ? 0x059669 : i == dst ? 0xD97706 : 0x2563EB;
        REAL x = (REAL)R[i].x, y = (REAL)R[i].y;
        int edge = i == sel ? 0xFFFFFF : 0x93C5FD;
        if (R[i].tint && R[i].up && !seen && i != src && i != dst) c = R[i].tint;
        if (markNodes.count(i)) { Pen ring(Color(255, 244, 114, 182), 4); g.DrawEllipse(&ring, x-33, y-33, 66.0f, 66.0f); }
        deviceIcon(g, R[i].type, x, y, c, edge);
        text(g, x, y + 8, name(i), 0xFFFFFF, 11, true);
        if (lsdb.count(i)) text(g, x, y - 38, to_string(lsdb[i].size()) + " links known", 0xFDE047, 11, true);
        if (flooding && R[i].type == 0 && R[i].up) {          // advertisements travelling to neighbours
            SolidBrush dot(col(0xF472B6));
            for (auto& l : L) if (usable(l) && (l.a == i || l.b == i)) {
                int o = l.a == i ? l.b : l.a; if (R[o].type != 0) continue;
                REAL f = wave / 45.0f;
                g.FillEllipse(&dot, x + (R[o].x - x)*f - 4, y + (R[o].y - y)*f - 4, 8.0f, 8.0f);
            }
        }
        if (R[i].type != 1) { box(g, x-34, y+27, 68, 15, 0x0F172A, 0x334155, 5); text(g, x, y + 27, ip(i), 0x94A3B8, 11, true); }
    }
    if (flying) {
        int to = nxt < 0 ? at : nxt;
        REAL x = (REAL)(R[at].x + (R[to].x - R[at].x) * t), y = (REAL)(R[at].y + (R[to].y - R[at].y) * t);
        SolidBrush halo(col(0xFDE047, 70)), dot(col(0xFDE047));
        g.FillEllipse(&halo, x-15, y-15, 30.0f, 30.0f); g.FillEllipse(&dot, x-7, y-7, 14.0f, 14.0f);
    }
    box(g, 8, 6, MAPW - 16, 48, 0x1E293B, 0x334155);
    logo(g, 16, 11, 38);
    text(g, 64, 10, "NetLab Simulator", 0xE2E8F0, 19);
    text(g, 65, 34, "Design, connect and troubleshoot networks", 0x94A3B8, 11);
    const char* keys[] = {"Source", "Destination", "Visited", "Down"}; int hues[] = {0x059669, 0xD97706, 0x7C3AED, 0xB91C1C};
    for (int i = 0; i < 4; i++) {
        SolidBrush b(col(hues[i])); g.FillEllipse(&b, 20.0f + 100*i, 503.0f, 10.0f, 10.0f);
        text(g, 34.0f + 100*i, 499, keys[i], 0x94A3B8);
    }
    box(g, 8, H, MAPW - 16, CON - 6, 0x020617, 0x334155);
    for (int i = std::max(0, (int)logs.size() - 7), row = 0; i < (int)logs.size(); i++, row++)
        text(g, 18, (REAL)(H + 6 + 16*row), logs[i], 0x4ADE80, 12, false, L"Consolas");

    box(g, MAPW, 0, PANEL, TOTAL, 0x1E293B, 0x334155, 2);
    for (int i = 0; i < 16; i++) {
        RECT b = btnRect(i);
        box(g, (REAL)b.left, (REAL)b.top, (REAL)(b.right - b.left), 28, i == 0 ? 0x2563EB : 0x334155, i == hoverButton ? 0x22D3EE : 0x475569);
        string label = BTN[i];
        if (i == 8) label = string("Add: ") + (addType == 0 ? "Router" : addType == 1 ? "Switch" : addType == 2 ? "PC" : "Server");
        if (i == 12) label = string("Cable: ") + (cableKind == 0 ? "Auto" : cableKind == 1 ? "Straight" : "Cross");
        glyph(g, i, b.left + 10.0f, b.top + 7.0f);
        text(g, (b.left + b.right) / 2.0f + 9, b.top + 5.0f, label, 0xF8FAFC, 13, true);
    }
    const char* heads[] = {"SIMULATE", "BUILD", "PROJECT"}; int headY[] = {7, 116, 194};
    for (int i = 0; i < 3; i++) text(g, MAPW + 16, (REAL)headY[i], heads[i], 0x94A3B8, 11);
    REAL x = MAPW + 15;
    box(g, MAPW + 8, 278, PANEL - 16, 50, 0x0F172A, 0x334155);
    box(g, MAPW + 8, 332, PANEL - 16, 212, 0x0F172A, 0x334155);
    box(g, MAPW + 8, 548, PANEL - 16, 96, 0x0F172A, 0x334155);
    int up = 0; for (auto& l : L) up += usable(l);
    text(g, MAPW + 180, 304, "Devices " + to_string(R.size()) + "    Cables up " + to_string(up) + "/" + to_string(L.size()), 0x94A3B8);
    string route = "none";
    if (!path.empty()) { route = ""; for (size_t i = 0; i < path.size(); i++) route += (i ? " > " : "") + name(path[i]); }
    text(g, x, 284, "Route: " + (route.size() > 46 ? route.substr(0, 43) + "..." : route), 0x22D3EE);
    text(g, x, 304, "Latency: " + (path.empty() ? string("-") : to_string(r.dist[dst]) + " ms"), 0x22D3EE);
    text(g, x, 510, "Sent " + to_string(sent) + "   Delivered " + to_string(delivered) + "   Dropped " + to_string(dropped) + (paused ? "   PAUSED" : ""), 0xFDE047);
    text(g, x, 338, "Routing table of source", 0xF8FAFC, 14);
    if (!r.dist.empty())
        for (int i = 0, row = 0; i < (int)R.size() && row < 8; i++) {
            if (i == src || R[i].type == 1) continue;
            vector<int> p = pathTo(r, i); REAL y = 362.0f + 18 * row++;
            text(g, x, y, name(i)); text(g, x + 60, y, ip(i), 0x94A3B8);
            text(g, x + 160, y, p.size() < 2 ? "unreachable" : "via " + name(p[1]));
            if (p.size() > 1) text(g, x + 260, y, to_string(r.dist[i]) + " ms");
        }
    const char* help[] = {"Click: add device. Drag: move it", "Cable: click two. Config: double-click",
        "Wheel on cable: change latency", "Right-click: menu of actions", "F1: help   Commands: box below"};
    if (hover >= 0 && hover < (int)R.size()) {
        text(g, x, 553, name(hover) + (R[hover].up ? "   ON" : "   OFF"), 0x22D3EE, 14);
        int row = 0;
        for (int k = 0; k < (int)L.size() && row < 4; k++) if (L[k].a == hover || L[k].b == hover) {
            int o = L[k].a == hover ? L[k].b : L[k].a;
            text(g, x, 573.0f + 17*row, "eth" + to_string(row) + "  " + (R[hover].type == 1 ? mac(k, hover) : cidr(k, hover)) + "  > " + name(o));
            row++;
        }
    } else for (int i = 0; i < 5; i++) text(g, x, 551.0f + 18*i, help[i], 0x64748B);
    if (!card.empty()) {
        REAL h = 52 + 18.0f * card.size();
        box(g, 16, 64, 350, h, 0x1E293B, 0xF472B6, 10);
        text(g, 30, 72, cardTitle, 0xF8FAFC, 15);
        text(g, 344, 70, "x", 0x94A3B8, 16);
        for (size_t i = 0; i < card.size(); i++) text(g, 30, 100 + 18.0f * i, card[i], 0xCBD5E1, 12);
    }
    if (tour >= 0 && splash == 0) drawTour(g);
    if (splash > 0) {
        SolidBrush shade(Color(255, 15, 23, 42)); g.FillRectangle(&shade, 0, 0, MAPW + PANEL, TOTAL);
        REAL cx = (MAPW + PANEL) / 2.0f;
        logo(g, cx - 75, 150, 150);
        std::wstring title = L"NetLab Simulator", sub = L"by Sheheryar Muzaffar  \x00B7  251201030";
        FontFamily family(L"Tahoma"); Font big(&family, 36, FontStyleBold, UnitPixel), small(&family, 15, FontStyleRegular, UnitPixel);
        StringFormat mid; mid.SetAlignment(StringAlignmentCenter);
        SolidBrush white(Color(255,248,250,252)), grey(Color(255,148,163,184)), bar(Color(255,6,182,212));
        g.DrawString(title.c_str(), -1, &big, PointF(cx, 325), &mid, &white);
        g.DrawString(sub.c_str(), -1, &small, PointF(cx, 380), &mid, &grey);
        g.FillRectangle(&bar, cx - 100, 425.0f, 200.0f * (90 - splash) / 90, 5.0f);
    }
}

// ===== 5. Input =====
int routerAt(int x, int y) {
    for (int i = 0; i < (int)R.size(); i++)
        if (std::hypot(x - R[i].x, y - R[i].y) <= 20) return i;
    return -1;
}
int linkAt(int x, int y) {                 // distance from point to line segment
    for (int i = 0; i < (int)L.size(); i++) {
        double ax = R[L[i].a].x, ay = R[L[i].a].y, dx = R[L[i].b].x - ax, dy = R[L[i].b].y - ay;
        double len = dx*dx + dy*dy;
        double u = len ? std::max(0.0, std::min(1.0, ((x-ax)*dx + (y-ay)*dy) / len)) : 0;
        if (std::hypot(x - ax - u*dx, y - ay - u*dy) < 8) return i;
    }
    return -1;
}
HWND mainWin;
void analyseMenu() {
    HMENU m = CreatePopupMenu();
    const char* items[] = {"Minimum spanning tree", "Single points of failure", "Backup routes", "Ping all hosts", "Compare algorithms"};
    for (int i = 0; i < 5; i++) AppendMenuA(m, MF_STRING, i + 1, items[i]);
    RECT b = btnRect(15); POINT p{b.left, b.bottom}; ClientToScreen(mainWin, &p);
    int id = TrackPopupMenu(m, TPM_RETURNCMD, p.x, p.y, 0, mainWin, 0);
    DestroyMenu(m); if (id) analyse(id - 1);
}
void leftClick(int x, int y, WPARAM keys) {
    for (int i = 0; i < 16; i++) {
        RECT b = btnRect(i); POINT p{x, y};
        if (PtInRect(&b, p)) { if (i == 15) analyseMenu(); else command(i); return; }
    }
    if (x >= MAPW) return;
    if (!card.empty() && x >= 16 && x <= 366 && y >= 64 && y <= 116 + 18 * (int)card.size()) { clearAnalysis(); return; }
    int i = routerAt(x, y);
    if (i < 0) {
        if (x > 20 && x < MAPW-20 && y > 70 && y < H-30) { remember(); R.push_back({x, y, true, addType}); sel = -1; }
    } else if (keys & MK_SHIFT)   { stopAll(); src = i; trail = ""; }
    else if (keys & MK_CONTROL)   { stopAll(); dst = i; trail = ""; }
    else if (sel < 0) sel = i;
    else {
        bool exists = false;
        for (auto& l : L) if ((l.a == sel && l.b == i) || (l.a == i && l.b == sel)) exists = true;
        if (sel != i && !exists) remember(), L.push_back({sel, i, 1, true, "", "", cableKind});
        if (sel != i && !exists && wrongCable(L.back())) msg = "Wrong cable type: the link stays down. Shift+right-click it to change.";
        sel = -1;
    }
}
int drag = -1; bool moved = false; POINT from; string lastMsg;
// ===== Themed native controls and command history =====
COLORREF rgb(int hex) { return RGB((hex >> 16) & 255, (hex >> 8) & 255, hex & 255); }
LRESULT themeControl(HDC dc) {
    static HBRUSH dark = CreateSolidBrush(rgb(0x0B1220)), pale = CreateSolidBrush(rgb(0xFFFFFF));
    SetTextColor(dc, rgb(light ? 0x0F172A : 0x4ADE80)); SetBkColor(dc, rgb(light ? 0xFFFFFF : 0x0B1220));
    return (LRESULT)(light ? pale : dark);
}
void drawButton(const DRAWITEMSTRUCT* d) {
    HBRUSH b = CreateSolidBrush(rgb(d->itemState & ODS_SELECTED ? 0x1D4ED8 : 0x2563EB));
    RECT area = d->rcItem; FillRect(d->hDC, &area, b); DeleteObject(b);
    char label[40]; GetWindowTextA(d->hwndItem, label, 40);
    SetBkMode(d->hDC, TRANSPARENT); SetTextColor(d->hDC, RGB(255,255,255));
    DrawTextA(d->hDC, label, -1, &area, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}
vector<string> typed; int recall = 0;
void remembercommand(const string& c) { if (!c.empty()) typed.push_back(c); recall = (int)typed.size(); }
void browse(HWND box, int step) {
    if (typed.empty()) return;
    recall = std::max(0, std::min((int)typed.size(), recall + step));
    string v = recall < (int)typed.size() ? typed[recall] : "";
    SetWindowTextA(box, v.c_str()); SendMessageA(box, EM_SETSEL, v.size(), v.size());
}

// ===== Device configuration window =====
HWND devName2, devWin, devInfo, devPort, devIp, devCmd, devOut; int dev = -1; string devName; vector<int> ports;
string crlf(const string& s) { string o; for (char c : s) { if (c == '\n') o += '\r'; o += c; } return o; }
void setText(HWND h, const string& s) {
    char old[4000]; GetWindowTextA(h, old, 4000);
    if (s != old) SetWindowTextA(h, s.c_str());
}
void refreshDevice() {
    if (!devWin) return;
    if (dev >= (int)R.size() || name(dev) != devName) { DestroyWindow(devWin); return; }
    string info = devName + (R[dev].up ? "   power: ON" : "   power: OFF") + "\n\nPort    Address    Connected to    State\n";
    vector<int> now;
    for (int k = 0; k < (int)L.size(); k++)
        if (L[k].a == dev || L[k].b == dev) {
            int other = L[k].a == dev ? L[k].b : L[k].a;
            info += "eth" + to_string(now.size()) + "    " + (R[dev].type == 1 ? mac(k, dev) : cidr(k, dev)) + "    " + name(other) + "    " + (usable(L[k]) ? "up" : "DOWN") + "\n";
            now.push_back(k);
        }
    info += "\n" + tables(dev);
    setText(devInfo, crlf(info));
    if (now.size() != ports.size()) {
        SendMessageA(devPort, CB_RESETCONTENT, 0, 0);
        for (size_t i = 0; i < now.size(); i++) SendMessageA(devPort, CB_ADDSTRING, 0, (LPARAM)("eth" + to_string(i)).c_str());
        SendMessageA(devPort, CB_SETCURSEL, 0, 0);
    }
    ports = now;
    string out;
    for (int i = std::max(0, (int)logs.size() - 9); i < (int)logs.size(); i++) out += logs[i] + "\n";
    setText(devOut, crlf(out));
}
void applyAddress(int port, const string& value) {
    unsigned a, b; int n, m;
    if (R[dev].type == 1) { say("Switch ports do not take IP addresses."); return; }
    if (port < 0 || port >= (int)ports.size()) { say("No such port. Connect a cable first."); return; }
    if (!parseCidr(value, a, n)) { say("Invalid address. Example: 192.168.1.1/24"); return; }
    for (int k = 0; k < (int)L.size(); k++)
        for (int d : {L[k].a, L[k].b})
            if (R[d].type != 1 && !(k == ports[port] && d == dev) && parseCidr(cidr(k, d), b, m) && a == b) { say("Address already used by " + name(d)); return; }
    remember(); Link& l = L[ports[port]];
    (l.a == dev ? l.ipa : l.ipb) = value;
    say(devName + " eth" + to_string(port) + " set to " + value + (usable(l) ? "" : "  (link down: both ends must share a subnet)"));
}
void deviceCommand() {
    char buf[200]; GetWindowTextA(devCmd, buf, 200); SetWindowTextA(devCmd, "");
    std::istringstream in(buf); string a, b, c; in >> a >> b >> c;
    string me = devName;
    if (a == "ping" || a == "traceroute") run(a + " " + me + " " + b);
    else if (a == "show" && b == "ip" && (c == "route" || c == "int")) run("show ip " + c + " " + me);
    else if (a == "shutdown") run("shutdown " + me);
    else if (a == "no" && b == "shutdown") run("no shutdown " + me);
    else if (a == "ip" && b.substr(0, 3) == "eth") applyAddress(atoi(b.c_str() + 3), c);
    else if (a == "show" && (b == "arp" || b == "mac-table")) run("show " + b + " " + me);
    else say("Try: ping X, show arp, show mac-table,, traceroute X, show ip route, show ip int, ip eth0 a.b.c.d/n, shutdown, no shutdown");
}
LRESULT CALLBACK devProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_DESTROY) { devWin = 0; return 0; }
    if (m == WM_CTLCOLOREDIT || m == WM_CTLCOLORSTATIC || m == WM_CTLCOLORLISTBOX) return themeControl((HDC)wp);
    if (m == WM_DRAWITEM) { drawButton((const DRAWITEMSTRUCT*)lp); return TRUE; }
    if (m == WM_COMMAND && HIWORD(wp) == BN_CLICKED && LOWORD(wp) == 4) {
        char buf[32]; GetWindowTextA(devName2, buf, 32); renameDevice(dev, buf);
        devName = name(dev); SetWindowTextA(w, (devName + " configuration").c_str());
        refreshDevice(); InvalidateRect(GetWindow(w, GW_OWNER), 0, FALSE); return 0;
    }
    if (m == WM_COMMAND && HIWORD(wp) == BN_CLICKED && LOWORD(wp) == 1) {
        char buf[64]; GetWindowTextA(devIp, buf, 64);
        applyAddress((int)SendMessageA(devPort, CB_GETCURSEL, 0, 0), buf);
    } else if (m == WM_COMMAND && HIWORD(wp) == BN_CLICKED && LOWORD(wp) == 3) {
        static COLORREF custom[16];
        CHOOSECOLORA cc{}; cc.lStructSize = sizeof(cc); cc.hwndOwner = w; cc.lpCustColors = custom; cc.Flags = CC_FULLOPEN;
        if (ChooseColorA(&cc)) { remember(); R[dev].tint = GetRValue(cc.rgbResult) << 16 | GetGValue(cc.rgbResult) << 8 | GetBValue(cc.rgbResult); }
    } else if (m == WM_COMMAND && HIWORD(wp) == BN_CLICKED && LOWORD(wp) == 2) { remember(); R[dev].up = !R[dev].up; }
    else return DefWindowProcA(w, m, wp, lp);
    refreshDevice(); InvalidateRect(GetWindow(w, GW_OWNER), 0, FALSE);
    return 0;
}
void openDevice(HWND owner, int i) {
    if (devWin) DestroyWindow(devWin);
    dev = i; devName = name(i); ports.assign(1000, 0);
    devWin = CreateWindowA("netdev", (devName + " configuration").c_str(), WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                           120, 80, 520, 540, owner, 0, GetModuleHandle(0), 0);
    auto make = [](const char* cls, const char* text, DWORD style, int x, int y, int w, int h, int id) {
        HWND c = CreateWindowA(cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, devWin, (HMENU)(INT_PTR)id, 0, 0);
        SendMessageA(c, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), 1);
        return c;
    };
    DWORD box = WS_BORDER | ES_MULTILINE | ES_READONLY | WS_VSCROLL;
    devInfo = make("EDIT", "", box, 10, 10, 485, 160, 0);
    make("STATIC", "Port", 0, 10, 184, 30, 18, 0);
    devPort = make("COMBOBOX", "", CBS_DROPDOWNLIST, 45, 180, 75, 200, 0);
    make("STATIC", "IP/prefix", 0, 132, 184, 55, 18, 0);
    devIp = make("EDIT", "", WS_BORDER, 192, 180, 160, 24, 0);
    make("BUTTON", "Apply", BS_OWNERDRAW, 362, 180, 60, 24, 1);
    make("BUTTON", "Power", BS_OWNERDRAW, 432, 180, 63, 24, 2);
    make("BUTTON", "Icon colour...", BS_OWNERDRAW, 385, 212, 110, 22, 3);
    make("STATIC", "Console", 0, 10, 215, 60, 18, 0);
    devName2 = make("EDIT", devName.c_str(), WS_BORDER, 190, 212, 100, 22, 0);
    make("BUTTON", "Rename", BS_OWNERDRAW, 296, 212, 70, 22, 4);
    devOut = make("EDIT", "", box, 10, 238, 485, 215, 0);
    devCmd = make("EDIT", "", WS_BORDER, 10, 462, 485, 26, 0);
    refreshDevice(); SetFocus(devCmd);
}

// ===== Menu, file dialogs and report =====
HMENU buildMenu() {
    HMENU bar = CreateMenu();
    auto add = [bar](const char* title, std::initializer_list<std::pair<int, const char*>> items) {
        HMENU m = CreatePopupMenu();
        for (auto& it : items) AppendMenuA(m, it.first ? MF_STRING : MF_SEPARATOR, it.first, it.second);
        AppendMenuA(bar, MF_POPUP, (UINT_PTR)m, title);
    };
    add("&File", {{107, "&New network"}, {120, "&Open...\tCtrl+O"}, {121, "&Save as...\tCtrl+S"}, {122, "&Export report..."}, {134, "Export &picture..."}, {0, ""}, {104, "Load &demo"}, {127, "E&xit"}});
    add("&Edit", {{110, "&Undo\tCtrl+Z"}, {109, "&Delete selected device\tDel"}, {0, ""}, {128, "Place &routers"}, {129, "Place s&witches"}, {130, "Place &PCs"}, {132, "Place ser&vers"}, {0, ""}, {112, "Change new &cable type"}});
    add("&Simulate", {{100, "&Send packet\tF5"}, {123, "&Pause / resume\tSpace"}, {124, "&Faster\t+"}, {125, "S&lower\t-"}, {0, ""}, {111, "&Traceroute"}});
    add("&Algorithms", {{101, "Show &Dijkstra"}, {102, "Show &BFS"}, {103, "Show D&FS"}, {0, ""}, {133, "&OSPF route exchange"}});
    add("&View", {{131, "&Light / dark theme"}});
    add("&Analyse", {{140, "&Minimum spanning tree"}, {141, "Single points of &failure"}, {142, "&Backup routes"}, {143, "&Ping all hosts"}, {144, "&Compare algorithms"}});
    add("&Help", {{136, "&Quick tour"}, {126, "&How to use\tF1"}, {135, "&About"}});
    return bar;
}
bool pick(HWND w, bool saving, const char* filter, const char* ext, string& out) {
    char buf[MAX_PATH] = "";
    OPENFILENAMEA o{}; o.lStructSize = sizeof(o); o.hwndOwner = w; o.lpstrFile = buf; o.nMaxFile = MAX_PATH;
    o.lpstrFilter = filter; o.lpstrDefExt = ext; o.Flags = OFN_NOCHANGEDIR | (saving ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    if (!(saving ? GetSaveFileNameA(&o) : GetOpenFileNameA(&o))) return false;
    out = buf; return true;
}
void exportReport(const string& path) {
    std::ofstream f(path.c_str());
    f << "NETWORK REPORT\n\nDevices\n";
    for (int i = 0; i < (int)R.size(); i++) f << "  " << name(i) << "  " << ip(i) << (R[i].up ? "  up" : "  down") << '\n';
    f << "\nCables\n";
    for (auto& l : L) f << "  " << name(l.a) << " - " << name(l.b) << "  " << l.cost << " ms  " << (l.up ? "up" : "down") << '\n';
    f << "\nPackets sent " << sent << ", delivered " << delivered << ", dropped " << dropped << "\n\nConsole log\n";
    for (auto& line : logs) f << "  " << line << '\n';
    msg = f ? "Report exported." : "Could not write the report.";
}
void exportPicture(const string& path) {
    Bitmap picture(MAPW, TOTAL);
    { Graphics g(&picture); HDC dc = g.GetHDC(); paint(dc); g.ReleaseHDC(dc); }
    const CLSID png = {0x557cf406, 0x1a04, 0x11d3, {0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
    std::wstring wide(path.begin(), path.end());
    msg = picture.Save(wide.c_str(), &png, 0) == Ok ? "Picture saved." : "Could not save the picture.";
}
void popup(HWND w, int x, int y) {
    int i = routerAt(x, y), k = i < 0 ? linkAt(x, y) : -1;
    HMENU m = CreatePopupMenu();
    auto item = [m](int id, const string& text) { AppendMenuA(m, id ? MF_STRING : MF_SEPARATOR, id, text.c_str()); };
    if (i >= 0) {
        item(1, "Configure " + name(i) + "..."); item(2, "Set as source"); item(3, "Set as destination");
        item(4, "Send packet to here"); item(5, R[i].up ? "Power off" : "Power on");
        if (R[i].type == 0 && src >= 0 && src != i)
            item(6, (R[i].deny.count(name(src)) ? "Allow traffic from " : "Block traffic from ") + name(src));
        item(0, ""); item(7, "Delete");
    } else if (k >= 0) {
        item(10, L[k].up ? "Fail this cable" : "Restore this cable"); item(0, "");
        item(11, "Automatic type"); item(12, "Straight-through"); item(13, "Crossover"); item(0, "");
        item(14, "Latency +10 ms"); item(15, "Latency -10 ms");
    } else if (x < MAPW && y < H - 30) {
        item(20, "Add router here"); item(21, "Add switch here"); item(22, "Add PC here"); item(23, "Add server here");
    } else { DestroyMenu(m); return; }
    POINT p{x, y}; ClientToScreen(w, &p);
    int id = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, w, 0);
    DestroyMenu(m);
    if (id == 1) openDevice(w, i);
    else if (id == 2 || id == 3) { stopAll(); (id == 2 ? src : dst) = i; }
    else if (id == 4) { dst = i; command(0); }
    else if (id == 5) { remember(); R[i].up = !R[i].up; }
    else if (id == 6) setRule(i, src, !R[i].deny.count(name(src)));
    else if (id == 7) removeRouter((remember(), i));
    else if (id >= 10 && id <= 15) {
        remember();
        if (id == 10) L[k].up = !L[k].up;
        else if (id <= 13) L[k].kind = id - 11;
        else L[k].cost = std::max(1, std::min(99, L[k].cost + (id == 14 ? 10 : -10)));
    } else if (id >= 20) { remember(); R.push_back({x, y, true, id - 20}); }
}
void menu(HWND w, int id) {
    const char* net = "Network (*.txt)\0*.txt\0";
    if (id >= 100 && id <= 112) command(id - 100);
    else if (id == 120) { if (pick(w, false, net, "txt", file)) { remember(); load(); } }
    else if (id == 121) { if (pick(w, true, net, "txt", file)) save(); }
    else if (id == 122) { string p; if (pick(w, true, "Text report (*.txt)\0*.txt\0", "txt", p)) exportReport(p); }
    else if (id == 123) { paused = !paused; msg = paused ? "Simulation paused." : "Simulation running."; }
    else if (id == 124 || id == 125) { speed = std::max(0.25, std::min(4.0, speed * (id == 124 ? 2 : 0.5))); msg = "Speed x" + to_string(speed).substr(0, 4); }
    else if (id == 126) MessageBoxA(w,
        "BUILD\nClick empty space to place a device; drag to move it.\nClick two devices to cable them.\nWheel over a cable sets latency.\nRight-click a device, cable or empty space for a menu.\n\n"
        "ROUTE\nShift+click = source, Ctrl+click = destination, F5 = send.\n\n"
        "COMMANDS\nping A B\ntraceroute A B\nconnect A B ms\ndisconnect A B\nshow devices\nshow ip route A\nshow ip int A\nshow arp A\nshow mac-table SW\nrename OLD NEW\ndeny ROUTER SOURCE / permit ROUTER SOURCE\ncable A B straight|cross|auto\nclear arp\nospf\nmst, weak, backup, pingall, compare\nshutdown A / no shutdown A\nundo, clear",
        "How to use", MB_OK);
    else if (id == 127) DestroyWindow(w);
    else if (id == 136) tour = 0;
    else if (id >= 140 && id <= 144) analyse(id - 140);
    else if (id == 135) MessageBoxA(w, "NetLab Simulator\nData Structures and Algorithms project in C++\n\nSheheryar Muzaffar - 251201030", "About", MB_OK | MB_ICONINFORMATION);
    else if (id == 134) { string p; if (pick(w, true, "PNG picture (*.png)\0*.png\0", "png", p)) exportPicture(p); }
    else if (id == 131) { light = !light; RedrawWindow(w, 0, 0, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN); }
    else if (id == 132) { addType = 3; msg = "Click the canvas to place servers."; }
    else if (id == 133) startOspf();
    else if (id >= 128 && id <= 130) { addType = id - 128; msg = "Click the canvas to place devices."; }
}

LRESULT CALLBACK proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
    if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
    if (m == WM_CTLCOLOREDIT || m == WM_CTLCOLORSTATIC || m == WM_CTLCOLORLISTBOX) return themeControl((HDC)wp);
    if (splash > 0 && (m == WM_LBUTTONDOWN || m == WM_RBUTTONUP)) { splash = 0; if (!std::ifstream("netlab.seen")) tour = 0; InvalidateRect(w, 0, FALSE); return 0; }
    if (tour >= 0 && splash == 0 && (m == WM_LBUTTONDOWN || m == WM_LBUTTONDBLCLK || m == WM_RBUTTONUP || m == WM_KEYDOWN || m == WM_MOUSEWHEEL)) {
        POINT p{x, y}; RECT n = tourNext(), k = tourSkip(); bool click = m == WM_LBUTTONDOWN || m == WM_LBUTTONDBLCLK;
        if ((click && PtInRect(&n, p)) || (m == WM_KEYDOWN && (wp == VK_RETURN || wp == VK_RIGHT))) { if (++tour > 5) endTour(); }
        else if ((click && PtInRect(&k, p)) || (m == WM_KEYDOWN && wp == VK_ESCAPE)) endTour();
        InvalidateRect(w, 0, FALSE); return 0;
    }
    if (m == WM_COMMAND) {
        if (HIWORD(wp) == 0 && lp == 0) { menu(w, LOWORD(wp)); InvalidateRect(w, 0, FALSE); }
        return 0;
    }
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_TIMER) {
        if (splash > 0 && --splash == 0 && !std::ifstream("netlab.seen")) tour = 0;
        step(); ospfStep(); refreshDevice();
        if (msg != lastMsg && scanShown >= (int)scan.size()) { say(msg); lastMsg = msg; }
    }
    else if (m == WM_LBUTTONDBLCLK) {
        int i = routerAt(x, y);
        if (i >= 0) { sel = -1; openDevice(w, i); }
    } else if (m == WM_LBUTTONDOWN) {
        SetFocus(w); drag = routerAt(x, y); moved = false; from = {x, y};
        if (drag < 0) leftClick(x, y, wp); else SetCapture(w);
    } else if (m == WM_MOUSEMOVE && drag < 0) {
        int i = routerAt(x, y), b = -1; POINT p{x, y};
        for (int k = 0; k < 16; k++) { RECT rc = btnRect(k); if (PtInRect(&rc, p)) b = k; }
        if (i == hover && b == hoverButton) return 0;
        hover = i; hoverButton = b;
    } else if (m == WM_MOUSEMOVE && drag >= 0) {
        if (!moved && std::hypot(x - from.x, y - from.y) > 5) { moved = true; remember(); }
        if (moved) { R[drag].x = std::max(30, std::min(MAPW - 30, x)); R[drag].y = std::max(80, std::min(H - 45, y)); }
    } else if (m == WM_LBUTTONUP && drag >= 0) {
        ReleaseCapture(); if (!moved) leftClick(from.x, from.y, wp); drag = -1;
    } else if (m == WM_KEYDOWN && (wp == VK_F5 || wp == VK_F1 || wp == VK_SPACE || wp == VK_ADD || wp == VK_SUBTRACT || wp == VK_OEM_PLUS || wp == VK_OEM_MINUS))
        menu(w, wp == VK_F5 ? 100 : wp == VK_F1 ? 126 : wp == VK_SPACE ? 123 : (wp == VK_ADD || wp == VK_OEM_PLUS) ? 124 : 125);
    else if (m == WM_KEYDOWN && (wp == 'O' || wp == 'S') && GetKeyState(VK_CONTROL) < 0) menu(w, wp == 'O' ? 120 : 121);
    else if (m == WM_KEYDOWN && wp == 'Z' && GetKeyState(VK_CONTROL) < 0) command(10);
    else if (m == WM_RBUTTONUP) popup(w, x, y);
    else if (m == WM_MOUSEWHEEL) {
        POINT p{x, y}; ScreenToClient(w, &p);
        int k = linkAt(p.x, p.y);
        if (k >= 0) L[k].cost = std::max(1, std::min(99, L[k].cost + (GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 1 : -1)));
    } else if (m == WM_KEYDOWN && wp == VK_DELETE && sel >= 0) removeRouter(sel);
    else if (m == WM_PAINT) {                    // double buffering: no flicker
        PAINTSTRUCT ps; HDC dc = BeginPaint(w, &ps), mem = CreateCompatibleDC(dc);
        HBITMAP bm = CreateCompatibleBitmap(dc, MAPW + PANEL, TOTAL);
        HGDIOBJ old = SelectObject(mem, bm);
        paint(mem); BitBlt(dc, 0, 0, MAPW + PANEL, TOTAL, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old); DeleteObject(bm); DeleteDC(mem); EndPaint(w, &ps);
        return 0;
    } else return DefWindowProcA(w, m, wp, lp);
    InvalidateRect(w, 0, FALSE);
    return 0;
}
int WINAPI WinMain(HINSTANCE h, HINSTANCE, LPSTR, int show) {
    GdiplusStartupInput gi; ULONG_PTR token; GdiplusStartup(&token, &gi, 0);
    WNDCLASSA c{}; c.lpfnWndProc = proc; c.hInstance = h; c.lpszClassName = "netsim";
    c.hCursor = LoadCursor(0, IDC_ARROW);
    WNDCLASSA dc{}; dc.lpfnWndProc = devProc; dc.hInstance = h; dc.lpszClassName = "netdev";
    dc.hCursor = c.hCursor; dc.hbrBackground = CreateSolidBrush(RGB(30,41,59)); dc.hIcon = LoadIconA(h, MAKEINTRESOURCEA(1)); RegisterClassA(&dc);
    c.style = CS_DBLCLKS; c.hIcon = LoadIconA(h, MAKEINTRESOURCEA(1));
    RegisterClassA(&c);
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT rc{0, 0, MAPW + PANEL, TOTAL + 30}; AdjustWindowRect(&rc, style, TRUE);
    HWND w = CreateWindowA("netsim", "NetLab Simulator", style, CW_USEDEFAULT, CW_USEDEFAULT,
                           rc.right - rc.left, rc.bottom - rc.top, 0, buildMenu(), h, 0);
    cli = CreateWindowA("EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                        120, TOTAL + 3, MAPW + PANEL - 124, 24, w, 0, h, 0);
    HWND prompt = CreateWindowA("STATIC", "  COMMAND  >", WS_CHILD | WS_VISIBLE | SS_CENTERIMAGE, 0, TOTAL, 120, 30, w, 0, h, 0);
    HFONT mono = CreateFontA(17, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FIXED_PITCH, "Consolas");
    SendMessageA(cli, WM_SETFONT, (WPARAM)mono, 1); SendMessageA(prompt, WM_SETFONT, (WPARAM)mono, 1);
    mainWin = w; demo(); ShowWindow(w, show); SetTimer(w, 1, 30, 0);
    MSG msg_;
    while (GetMessageA(&msg_, 0, 0, 0) > 0) { if (msg_.hwnd == cli && msg_.message == WM_KEYDOWN && msg_.wParam == VK_RETURN) {
            char buf[200]; GetWindowTextA(cli, buf, 200); SetWindowTextA(cli, "");
            remembercommand(buf); run(buf); InvalidateRect(w, 0, FALSE); continue;
        }
        if (msg_.message == WM_KEYDOWN && (msg_.wParam == VK_UP || msg_.wParam == VK_DOWN) && (msg_.hwnd == cli || (devWin && msg_.hwnd == devCmd))) {
            browse(msg_.hwnd, msg_.wParam == VK_UP ? -1 : 1); continue;
        }
        if (devWin && msg_.hwnd == devCmd && msg_.message == WM_KEYDOWN && msg_.wParam == VK_RETURN) {
            deviceCommand(); refreshDevice(); InvalidateRect(w, 0, FALSE); continue;
        }
        TranslateMessage(&msg_); DispatchMessageA(&msg_); }
    GdiplusShutdown(token);
    return 0;
}
