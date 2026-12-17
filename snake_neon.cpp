// Snake Neon - dependency-free game: a native window on Windows, terminal elsewhere.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <deque>
#include <fstream>
#include <random>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#if defined(__MINGW32__)
// MinGW does not link gdi32 by default. Resolve GDI at runtime so a plain
// "g++ snake_neon.cpp -o snake_neon" command works without extra link flags.
static HFONT (WINAPI* pCreateFontW)(int, int, int, int, int, DWORD, DWORD, DWORD,
                                    DWORD, DWORD, DWORD, DWORD, DWORD, LPCWSTR) = nullptr;
static HBRUSH (WINAPI* pCreateSolidBrush)(COLORREF) = nullptr;
static BOOL (WINAPI* pDeleteObject)(HGDIOBJ) = nullptr;
static HPEN (WINAPI* pCreatePen)(int, int, COLORREF) = nullptr;
static HGDIOBJ (WINAPI* pGetStockObject)(int) = nullptr;
static HGDIOBJ (WINAPI* pSelectObject)(HDC, HGDIOBJ) = nullptr;
static BOOL (WINAPI* pRectangle)(HDC, int, int, int, int) = nullptr;
static BOOL (WINAPI* pMoveToEx)(HDC, int, int, LPPOINT) = nullptr;
static BOOL (WINAPI* pLineTo)(HDC, int, int) = nullptr;
static COLORREF (WINAPI* pSetTextColor)(HDC, COLORREF) = nullptr;
static int (WINAPI* pSetBkMode)(HDC, int) = nullptr;
static BOOL (WINAPI* pGetTextExtentPoint32A)(HDC, LPCSTR, int, LPSIZE) = nullptr;
static BOOL (WINAPI* pTextOutA)(HDC, int, int, LPCSTR, int) = nullptr;
static BOOL (WINAPI* pEllipse)(HDC, int, int, int, int) = nullptr;
static BOOL (WINAPI* pRoundRect)(HDC, int, int, int, int, int, int) = nullptr;
static HDC (WINAPI* pCreateCompatibleDC)(HDC) = nullptr;
static HBITMAP (WINAPI* pCreateCompatibleBitmap)(HDC, int, int) = nullptr;
static BOOL (WINAPI* pBitBlt)(HDC, int, int, int, int, HDC, int, int, DWORD) = nullptr;
static BOOL (WINAPI* pDeleteDC)(HDC) = nullptr;

#define CreateFontW pCreateFontW
#define CreateSolidBrush pCreateSolidBrush
#define DeleteObject pDeleteObject
#define CreatePen pCreatePen
#define GetStockObject pGetStockObject
#define SelectObject pSelectObject
#define Rectangle pRectangle
#define MoveToEx pMoveToEx
#define LineTo pLineTo
#define SetTextColor pSetTextColor
#define SetBkMode pSetBkMode
#define GetTextExtentPoint32A pGetTextExtentPoint32A
#define TextOutA pTextOutA
#define Ellipse pEllipse
#define RoundRect pRoundRect
#define CreateCompatibleDC pCreateCompatibleDC
#define CreateCompatibleBitmap pCreateCompatibleBitmap
#define BitBlt pBitBlt
#define DeleteDC pDeleteDC

static bool initGdi() {
    HMODULE h = GetModuleHandleW(L"gdi32.dll");
    if (!h) h = LoadLibraryW(L"gdi32.dll");
    if (!h) return false;
#define LOAD_GDI(name) \
    p##name = reinterpret_cast<decltype(p##name)>(GetProcAddress(h, #name)); \
    if (!p##name) return false;
    LOAD_GDI(CreateFontW)
    LOAD_GDI(CreateSolidBrush)
    LOAD_GDI(DeleteObject)
    LOAD_GDI(CreatePen)
    LOAD_GDI(GetStockObject)
    LOAD_GDI(SelectObject)
    LOAD_GDI(Rectangle)
    LOAD_GDI(MoveToEx)
    LOAD_GDI(LineTo)
    LOAD_GDI(SetTextColor)
    LOAD_GDI(SetBkMode)
    LOAD_GDI(GetTextExtentPoint32A)
    LOAD_GDI(TextOutA)
    LOAD_GDI(Ellipse)
    LOAD_GDI(RoundRect)
    LOAD_GDI(CreateCompatibleDC)
    LOAD_GDI(CreateCompatibleBitmap)
    LOAD_GDI(BitBlt)
    LOAD_GDI(DeleteDC)
#undef LOAD_GDI
    return true;
}
#endif
#else
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace {

const char* kBestFile = ".snake_neon_best.txt";
constexpr int kGridW = 40;
constexpr int kGridH = 22;

struct Color { int r = -1, g = -1, b = -1; };
bool operator==(const Color& a, const Color& b) { return a.r == b.r && a.g == b.g && a.b == b.b; }
bool operator!=(const Color& a, const Color& b) { return !(a == b); }
Color lerp(Color a, Color b, double t) {
    auto mix = [t](int x, int y) { return static_cast<int>(x + (y - x) * t + 0.5); };
    return {mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b)};
}

struct Pos {
    int x = 0, y = 0;
    bool operator==(const Pos& o) const { return x == o.x && y == o.y; }
};
enum class Dir { Up, Down, Left, Right };
enum class Mode { Playing, Paused, Over, Quit };
enum class Key { None, Up, Down, Left, Right, Pause, Restart, Quit };

std::mt19937 rng(std::random_device{}());
std::deque<Pos> snake;
std::vector<Pos> stars;
Pos food{};
Dir dir = Dir::Right;
Mode mode = Mode::Playing;
int score = 0, best = 0, level = 1;

std::string pad(int v, int width) {
    char b[32];
    std::snprintf(b, sizeof(b), "%0*d", width, v);
    return b;
}

int loadBest() {
    std::ifstream f(kBestFile);
    int v = 0;
    if (f >> v && v > 0) return v;
    return 0;
}
void saveBest(int v) {
    std::ofstream f(kBestFile);
    if (f) f << v << '\n';
}

void spawnFood() {
    std::vector<Pos> free;
    for (int y = 0; y < kGridH; ++y)
        for (int x = 0; x < kGridW; ++x) {
            Pos p{x, y};
            if (std::find(snake.begin(), snake.end(), p) == snake.end()) free.push_back(p);
        }
    if (free.empty()) { mode = Mode::Over; return; }
    food = free[rng() % free.size()];
}

void generateStars() {
    stars.clear();
    std::uniform_int_distribution<int> dx(0, kGridW - 1), dy(0, kGridH - 1);
    for (int i = 0; i < 38; ++i) stars.push_back({dx(rng), dy(rng)});
}

void resetGame() {
    snake.clear();
    const int cx = kGridW / 2, cy = kGridH / 2;
    for (int i = 0; i < 5; ++i) snake.push_back({cx - i, cy});
    dir = Dir::Right;
    score = 0;
    level = 1;
    mode = Mode::Playing;
    spawnFood();
}

#if defined(_WIN32)
using PlaySoundFn = BOOL (WINAPI*)(LPCSTR, HMODULE, DWORD);
constexpr DWORD kSndAsync = 0x0001;
constexpr DWORD kSndMemory = 0x0004;

std::vector<unsigned char> makeScreamWav() {
    constexpr int kRate = 22050;
    constexpr double kDuration = 2.2;
    const int count = static_cast<int>(kRate * kDuration);
    std::vector<unsigned char> wav(44 + count, 0);
    auto put16 = [&](int off, int v) {
        wav[off] = static_cast<unsigned char>(v & 0xFF);
        wav[off + 1] = static_cast<unsigned char>((v >> 8) & 0xFF);
    };
    auto put32 = [&](int off, int v) {
        for (int i = 0; i < 4; ++i) wav[off + i] = static_cast<unsigned char>((v >> (8 * i)) & 0xFF);
    };
    const char riff[] = "RIFF", wave[] = "WAVE", fmt[] = "fmt ", data[] = "data";
    std::copy(riff, riff + 4, wav.begin());
    put32(4, 36 + count);
    std::copy(wave, wave + 4, wav.begin() + 8);
    std::copy(fmt, fmt + 4, wav.begin() + 12);
    put32(16, 16);
    put16(20, 1);
    put16(22, 1);
    put32(24, kRate);
    put32(28, kRate);
    put16(32, 1);
    put16(34, 8);
    std::copy(data, data + 4, wav.begin() + 36);
    put32(40, count);

    unsigned int seed = 0x1234ABCD;
    double phase = 0.0;
    for (int i = 0; i < count; ++i) {
        const double t = static_cast<double>(i) / kRate;
        double freq;
        if (t < 0.15) freq = 900.0 + (2400.0 - 900.0) * (t / 0.15);
        else freq = 140.0 + 2260.0 * std::exp(-1.8 * (t - 0.15));
        freq *= 1.0 + 0.09 * std::sin(2.0 * 3.14159265 * 8.0 * t);
        phase += 2.0 * 3.14159265 * freq / kRate;
        if (phase > 2.0 * 3.14159265) phase -= 2.0 * 3.14159265;

        double env = 1.0;
        if (t < 0.02) env = t / 0.02;
        if (t > kDuration - 0.35) env = std::max(0.0, (kDuration - t) / 0.35);
        seed = seed * 1664525u + 1013904223u;
        const double noise = ((seed >> 16) / 32768.0) - 1.0;
        const double waveSample = 0.55 * std::sin(phase) + 0.28 * std::sin(2.0 * phase)
                                + 0.18 * std::sin(3.0 * phase) + 0.12 * noise;
        const int v = 128 + static_cast<int>(std::max(-1.0, std::min(1.0, waveSample * env)) * 55.0);
        wav[44 + i] = static_cast<unsigned char>(v);
    }
    return wav;
}

void playDeathSound() {
    static PlaySoundFn playSound = nullptr;
    if (!playSound) {
        HMODULE h = GetModuleHandleW(L"winmm.dll");
        if (!h) h = LoadLibraryW(L"winmm.dll");
        if (!h) return;
        playSound = reinterpret_cast<PlaySoundFn>(GetProcAddress(h, "PlaySoundA"));
        if (!playSound) return;
    }
    static const std::vector<unsigned char> wav = makeScreamWav();
    playSound(reinterpret_cast<LPCSTR>(wav.data()), nullptr,
              kSndMemory | kSndAsync | 0x0002);
}
#endif

void gameOver() {
    mode = Mode::Over;
#if defined(_WIN32)
    playDeathSound();
#endif
    if (score > best) { best = score; saveBest(best); }
}

void step() {
    Pos head = snake.front();
    switch (dir) {
        case Dir::Up: --head.y; break;
        case Dir::Down: ++head.y; break;
        case Dir::Left: --head.x; break;
        case Dir::Right: ++head.x; break;
    }
    if (head.x < 0 || head.x >= kGridW || head.y < 0 || head.y >= kGridH) { gameOver(); return; }

    const bool grow = (head == food);
    auto check = snake;
    if (!grow) check.pop_back();
    if (std::find(check.begin(), check.end(), head) != check.end()) { gameOver(); return; }

    snake.push_front(head);
    if (grow) {
        score += 10;
        level = 1 + score / 40;
        spawnFood();
        if (score > best) { best = score; saveBest(best); }
    } else {
        snake.pop_back();
    }
}

int tickMs() { return std::max(66, 180 - (level - 1) * 22); }
std::string speedName() {
    if (level >= 6) return "INSANE";
    if (level >= 5) return "TURBO";
    if (level >= 4) return "FAST";
    if (level >= 2) return "NORMAL";
    return "SLOW";
}

#if defined(_WIN32)
namespace gui {

constexpr int kCell = 18;
constexpr int kBX = 40, kBY = 112;
constexpr int kBoardW = kGridW * kCell;
constexpr int kBoardH = kGridH * kCell;
constexpr int kPanelX = kBX + kBoardW + 28;
constexpr int kPanelW = 214;
constexpr int kWinW = kPanelX + kPanelW + 40;
constexpr int kWinH = kBY + kBoardH + 56;

HFONT fTitle = nullptr, fHud = nullptr, fNorm = nullptr, fSmall = nullptr;

HFONT makeFont(int h, int weight) {
    return CreateFontW(h, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                       DEFAULT_PITCH | FF_DONTCARE, L"Consolas");
}
COLORREF cref(const Color& c) {
    return RGB(std::max(0, c.r), std::max(0, c.g), std::max(0, c.b));
}
void fill(HDC dc, int x, int y, int w, int h, COLORREF c) {
    HBRUSH b = CreateSolidBrush(c);
    RECT r{x, y, x + w, y + h};
    FillRect(dc, &r, b);
    DeleteObject(b);
}
void frame(HDC dc, int x, int y, int w, int h, COLORREF c, int pw) {
    HPEN p = CreatePen(PS_SOLID, pw, c);
    HBRUSH ob = (HBRUSH)SelectObject(dc, GetStockObject(NULL_BRUSH));
    HPEN op = (HPEN)SelectObject(dc, p);
    Rectangle(dc, x, y, x + w, y + h);
    SelectObject(dc, op);
    SelectObject(dc, ob);
    DeleteObject(p);
}
void line(HDC dc, int x1, int y1, int x2, int y2, COLORREF c) {
    HPEN p = CreatePen(PS_SOLID, 1, c);
    HPEN op = (HPEN)SelectObject(dc, p);
    MoveToEx(dc, x1, y1, nullptr);
    LineTo(dc, x2, y2);
    SelectObject(dc, op);
    DeleteObject(p);
}
void text(HDC dc, int x, int y, const std::string& s, COLORREF c, HFONT f,
          bool center = false, int width = 0) {
    HFONT of = (HFONT)SelectObject(dc, f);
    SetTextColor(dc, c);
    SetBkMode(dc, TRANSPARENT);
    int tx = x;
    if (center) {
        SIZE sz{};
        GetTextExtentPoint32A(dc, s.c_str(), (int)s.size(), &sz);
        tx += (width - sz.cx) / 2;
    }
    TextOutA(dc, tx, y, s.c_str(), (int)s.size());
    SelectObject(dc, of);
}
void textRight(HDC dc, int right, int y, const std::string& s, COLORREF c, HFONT f) {
    HFONT of = (HFONT)SelectObject(dc, f);
    SetTextColor(dc, c);
    SetBkMode(dc, TRANSPARENT);
    SIZE sz{};
    GetTextExtentPoint32A(dc, s.c_str(), (int)s.size(), &sz);
    TextOutA(dc, right - sz.cx, y, s.c_str(), (int)s.size());
    SelectObject(dc, of);
}

void drawTitle(HDC dc) {
    const std::string s = "SNAKE // NEON";
    HFONT of = (HFONT)SelectObject(dc, fTitle);
    int total = 0;
    for (char ch : s) {
        SIZE sz{};
        std::string one(1, ch);
        GetTextExtentPoint32A(dc, one.c_str(), 1, &sz);
        total += sz.cx;
    }
    int x = kBX + (kBoardW - total) / 2;
    for (std::size_t i = 0; i < s.size(); ++i) {
        std::string one(1, s[i]);
        Color c = lerp(Color{0, 225, 255}, Color{255, 80, 160},
                       static_cast<double>(i) / (s.size() - 1));
        SetTextColor(dc, cref(c));
        SetBkMode(dc, TRANSPARENT);
        TextOutA(dc, x, 26, one.c_str(), 1);
        SIZE sz{};
        GetTextExtentPoint32A(dc, one.c_str(), 1, &sz);
        x += sz.cx;
    }
    SelectObject(dc, of);
    text(dc, kBX, 64, "A LITTLE ARCADE CLASSIC", RGB(95, 115, 155), fSmall, true, kBoardW);
}

void drawBoard(HDC dc, long long ms) {
    fill(dc, kBX - 6, kBY - 6, kBoardW + 12, kBoardH + 12, RGB(4, 8, 20));
    for (int y = 0; y < kGridH; ++y)
        for (int x = 0; x < kGridW; ++x)
            fill(dc, kBX + x * kCell, kBY + y * kCell, kCell, kCell,
                 ((x + y) & 1) ? RGB(8, 12, 28) : RGB(11, 16, 35));

    for (const auto& s : stars)
        fill(dc, kBX + s.x * kCell + 8, kBY + s.y * kCell + 8, 2, 2, RGB(45, 70, 110));

    const int fx = kBX + food.x * kCell + kCell / 2;
    const int fy = kBY + food.y * kCell + kCell / 2;
    const bool pulse = (ms / 220) % 2 == 0;
    const int base = 6 + (pulse ? 1 : 0);
    for (int ring = 3; ring >= 1; --ring) {
        int r = base + ring * 3;
        COLORREF c = ring == 3 ? RGB(60, 12, 35) : (ring == 2 ? RGB(140, 25, 75) : RGB(255, 90, 150));
        HBRUSH b = CreateSolidBrush(c);
        HBRUSH ob = (HBRUSH)SelectObject(dc, b);
        Ellipse(dc, fx - r, fy - r, fx + r, fy + r);
        SelectObject(dc, ob);
        DeleteObject(b);
    }

    for (std::size_t i = snake.size(); i-- > 0;) {
        const double t = snake.size() == 1 ? 1.0 : static_cast<double>(i) / (snake.size() - 1);
        Color body = lerp(Color{110, 255, 200}, Color{0, 130, 120}, t);
        if (i % 2 == 1) body = lerp(body, Color{255, 255, 255}, 0.07);
        const std::size_t fromTail = snake.size() - 1 - i;
        if (fromTail < 3) body = lerp(body, Color{0, 18, 22}, (3 - fromTail) * 0.10);

        const int px = kBX + snake[i].x * kCell;
        const int py = kBY + snake[i].y * kCell;
        HBRUSH b = CreateSolidBrush(cref(body));
        HBRUSH ob = (HBRUSH)SelectObject(dc, b);
        RoundRect(dc, px + 2, py + 2, px + kCell - 2, py + kCell - 2, 6, 6);
        SelectObject(dc, ob);
        DeleteObject(b);
        fill(dc, px + 4, py + 4, kCell - 8, 3, RGB(215, 255, 235));

        if (i == 0) {
            const COLORREF eye = RGB(20, 35, 5);
            if (dir == Dir::Right) { fill(dc, px + 12, py + 5, 3, 3, eye); fill(dc, px + 12, py + 11, 3, 3, eye); }
            else if (dir == Dir::Left) { fill(dc, px + 4, py + 5, 3, 3, eye); fill(dc, px + 4, py + 11, 3, 3, eye); }
            else if (dir == Dir::Up) { fill(dc, px + 5, py + 4, 3, 3, eye); fill(dc, px + 11, py + 4, 3, 3, eye); }
            else { fill(dc, px + 5, py + 12, 3, 3, eye); fill(dc, px + 11, py + 12, 3, 3, eye); }
        }
    }

    frame(dc, kBX - 3, kBY - 3, kBoardW + 6, kBoardH + 6, RGB(0, 110, 145), 4);
    frame(dc, kBX, kBY, kBoardW, kBoardH, RGB(0, 225, 255), 2);
}

void drawPanel(HDC dc) {
    fill(dc, kPanelX, kBY, kPanelW, kBoardH, RGB(8, 12, 28));
    frame(dc, kPanelX, kBY, kPanelW, kBoardH, RGB(0, 190, 220), 2);
    text(dc, kPanelX + 12, kBY + 12, "STATUS", RGB(255, 215, 100), fHud);
    line(dc, kPanelX + 8, kBY + 38, kPanelX + kPanelW - 8, kBY + 38, RGB(0, 110, 145));

    int y = kBY + 52;
    auto row = [&](const std::string& label, const std::string& value, COLORREF c) {
        text(dc, kPanelX + 12, y, label, RGB(105, 135, 175), fNorm);
        textRight(dc, kPanelX + kPanelW - 12, y, value, c, fNorm);
        y += 26;
    };
    row("SCORE", pad(score, 4), RGB(255, 225, 110));
    row("BEST", pad(best, 4), RGB(255, 125, 175));
    row("LEVEL", pad(level, 2), RGB(120, 240, 255));
    row("SPEED", speedName(), RGB(165, 200, 255));

    y += 10;
    line(dc, kPanelX + 8, y - 4, kPanelX + kPanelW - 8, y - 4, RGB(0, 110, 145));
    text(dc, kPanelX + 12, y, "CONTROLS", RGB(255, 215, 100), fNorm);
    y += 24;
    const char* keys[] = {"WASD / ARROWS", "SPACE   PAUSE", "R       RESTART", "Q       QUIT"};
    for (const char* k : keys) { text(dc, kPanelX + 12, y, k, RGB(145, 180, 225), fSmall); y += 22; }

    y += 8;
    line(dc, kPanelX + 8, y - 4, kPanelX + kPanelW - 8, y - 4, RGB(0, 110, 145));
    text(dc, kPanelX + 12, y, "FOOD   +10", RGB(255, 120, 165), fSmall); y += 22;
    text(dc, kPanelX + 12, y, "LEVEL  +40", RGB(120, 240, 255), fSmall); y += 22;
    text(dc, kPanelX + 12, y, "STAY IN THE GRID", RGB(80, 100, 140), fSmall);
}

void drawOverlay(HDC dc, const std::string& head, const std::vector<std::string>& lines,
                 COLORREF accent) {
    fill(dc, kBX, kBY, kBoardW, kBoardH, RGB(3, 5, 14));
    frame(dc, kBX + 150, kBY + 130, kBoardW - 300, 150, accent, 2);
    text(dc, kBX, kBY + 150, head, accent, fTitle, true, kBoardW);
    for (std::size_t i = 0; i < lines.size(); ++i)
        text(dc, kBX, kBY + 208 + (int)i * 32, lines[i], RGB(220, 235, 255), fNorm, true, kBoardW);
}

void render(HDC dc, long long ms) {
    fill(dc, 0, 0, kWinW, kWinH, RGB(2, 4, 12));
    drawTitle(dc);
    drawBoard(dc, ms);
    drawPanel(dc);
    text(dc, 0, kBY + kBoardH + 18,
         "WASD / ARROWS: MOVE    SPACE: PAUSE    R: RESTART    Q: QUIT",
         RGB(110, 135, 175), fSmall, true, kWinW);
    if (mode == Mode::Paused)
        drawOverlay(dc, "PAUSED", {"PRESS SPACE TO RESUME"}, RGB(0, 225, 255));
    else if (mode == Mode::Over)
        drawOverlay(dc, "GAME OVER",
                    {"SCORE " + pad(score, 4) + "    BEST " + pad(best, 4),
                     "PRESS [R] TO RESTART     [Q] TO QUIT"},
                    RGB(255, 80, 150));
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_KEYDOWN:
            if (wp == 'Q' || wp == VK_ESCAPE) { PostQuitMessage(0); return 0; }
            if (wp == VK_SPACE) {
                if (mode == Mode::Playing) mode = Mode::Paused;
                else if (mode == Mode::Paused) mode = Mode::Playing;
                return 0;
            }
            if (wp == 'R' || wp == 'r') { resetGame(); return 0; }
            if (mode == Mode::Playing) {
                if ((wp == VK_UP || wp == 'W' || wp == 'w') && dir != Dir::Down) dir = Dir::Up;
                else if ((wp == VK_DOWN || wp == 'S' || wp == 's') && dir != Dir::Up) dir = Dir::Down;
                else if ((wp == VK_LEFT || wp == 'A' || wp == 'a') && dir != Dir::Right) dir = Dir::Left;
                else if ((wp == VK_RIGHT || wp == 'D' || wp == 'd') && dir != Dir::Left) dir = Dir::Right;
            }
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            HDC mem = CreateCompatibleDC(hdc);
            HBITMAP bmp = CreateCompatibleBitmap(hdc, kWinW, kWinH);
            HBITMAP ob = (HBITMAP)SelectObject(mem, bmp);
            render(mem, static_cast<long long>(GetTickCount64()));
            BitBlt(hdc, 0, 0, kWinW, kWinH, mem, 0, 0, SRCCOPY);
            SelectObject(mem, ob);
            DeleteObject(bmp);
            DeleteDC(mem);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

}  // namespace gui
#endif

#if !defined(_WIN32)
std::string fg(const Color& c) {
    char b[48];
    std::snprintf(b, sizeof(b), "\033[38;2;%d;%d;%dm", c.r, c.g, c.b);
    return b;
}
std::string bg(const Color& c) {
    char b[48];
    std::snprintf(b, sizeof(b), "\033[48;2;%d;%d;%dm", c.r, c.g, c.b);
    return b;
}
std::vector<std::string> glyphs(const std::string& s) {
    std::vector<std::string> out;
    for (std::size_t i = 0; i < s.size();) {
        std::size_t j = i + 1;
        while (j < s.size() && (static_cast<unsigned char>(s[j]) & 0xC0) == 0x80) ++j;
        out.push_back(s.substr(i, j - i));
        i = j;
    }
    return out;
}
std::string repeat(const std::string& g, int n) {
    std::string s;
    for (int i = 0; i < n; ++i) s += g;
    return s;
}

constexpr int kCellW = 2, kBX = 2, kBY = 4;
constexpr int kFrameW = kGridW * kCellW + 2, kGap = 3, kPanelW = 24;
constexpr int kPanelX = kBX + kFrameW + kGap, kCanvasW = kPanelX + kPanelW + 2;
constexpr int kCanvasH = kBY + kGridH + 6;

struct Cell { std::string glyph = " "; Color fore{}, back{}; };
class Canvas {
public:
    Canvas() : cells(static_cast<std::size_t>(kCanvasW) * kCanvasH) {}
    void set(int x, int y, const std::string& g, const Color& f = {}, const Color& b = {}) {
        if (x < 0 || x >= kCanvasW || y < 0 || y >= kCanvasH) return;
        cells[static_cast<std::size_t>(y) * kCanvasW + x] = Cell{g, f, b};
    }
    void text(int x, int y, const std::string& s, const Color& f = {}, const Color& b = {}) {
        int cx = x;
        for (const auto& g : glyphs(s)) set(cx++, y, g, f, b);
    }
    void center(int x, int y, int w, const std::string& s, const Color& f = {}, const Color& b = {}) {
        text(x + (w - static_cast<int>(glyphs(s).size())) / 2, y, s, f, b);
    }
    void fillRect(int x, int y, int w, int h, const Color& b) {
        for (int yy = y; yy < y + h; ++yy)
            for (int xx = x; xx < x + w; ++xx) set(xx, yy, " ", {}, b);
    }
    void dimRect(int x, int y, int w, int h, const Color& toward, double amount) {
        for (int yy = y; yy < y + h; ++yy)
            for (int xx = x; xx < x + w; ++xx) {
                Cell& c = cells[static_cast<std::size_t>(yy) * kCanvasW + xx];
                if (c.back.r >= 0) c.back = lerp(c.back, toward, amount);
                if (c.fore.r >= 0) c.fore = lerp(c.fore, toward, amount);
            }
    }
    void border(int x, int y, int w, int h, const Color& line, const Color& back) {
        text(x, y, "╔" + repeat("═", w - 2) + "╗", line, back);
        text(x, y + h - 1, "╚" + repeat("═", w - 2) + "╝", line, back);
        for (int yy = y + 1; yy < y + h - 1; ++yy) {
            set(x, yy, "║", line, back);
            set(x + w - 1, yy, "║", line, back);
        }
    }
    void divider(int x, int y, int w, const Color& line, const Color& back) {
        text(x + 1, y, repeat("─", w - 2), line, back);
    }
    std::string render() const {
        std::string out;
        Color curF{}, curB{};
        for (int y = 0; y < kCanvasH; ++y) {
            out += "\033[" + std::to_string(y + 1) + ";1H";
            for (int x = 0; x < kCanvasW; ++x) {
                const Cell& c = cells[static_cast<std::size_t>(y) * kCanvasW + x];
                if (c.fore != curF || c.back != curB) {
                    out += "\033[0m";
                    if (c.fore.r >= 0) out += fg(c.fore);
                    if (c.back.r >= 0) out += bg(c.back);
                    curF = c.fore;
                    curB = c.back;
                }
                out += c.glyph;
            }
        }
        out += "\033[0m";
        return out;
    }
private:
    std::vector<Cell> cells;
};

Dir directionTo(const Pos& from, const Pos& to) {
    if (to.x > from.x) return Dir::Right;
    if (to.x < from.x) return Dir::Left;
    if (to.y > from.y) return Dir::Down;
    return Dir::Up;
}
int dirBit(Dir d) {
    switch (d) {
        case Dir::Up: return 1;
        case Dir::Down: return 2;
        case Dir::Left: return 4;
        default: return 8;
    }
}
std::pair<std::string, std::string> spineGlyphs(int mask) {
    const bool u = (mask & 1) != 0, dn = (mask & 2) != 0;
    const bool l = (mask & 4) != 0, r = (mask & 8) != 0;
    if (u && dn) return {"│", "│"};
    if (l && r) return {"─", "─"};
    if (l && dn) return {"─", "╮"};
    if (l && u) return {"─", "╯"};
    if (r && dn) return {"╭", "─"};
    if (r && u) return {"╰", "─"};
    if (u || dn) return {"│", " "};
    if (l || r) return {"─", " "};
    return {"·", " "};
}
std::pair<std::string, std::string> headGlyphs(Dir d) {
    switch (d) {
        case Dir::Right: return {"◉", "›"};
        case Dir::Left: return {"‹", "◉"};
        case Dir::Up: return {"⋀", "⋀"};
        default: return {"⋁", "⋁"};
    }
}
std::string tongueGlyph(Dir d) {
    switch (d) {
        case Dir::Right: return "≻";
        case Dir::Left: return "≺";
        case Dir::Up: return "⌃";
        default: return "⌄";
    }
}
void drawTitle(Canvas& c) {
    const std::string title = "◆  SNAKE  //  NEON  ◆";
    const auto gs = glyphs(title);
    const int start = kBX + (kFrameW - static_cast<int>(gs.size())) / 2;
    for (std::size_t i = 0; i < gs.size(); ++i)
        c.text(start + (int)i, 1, gs[i],
               lerp(Color{0, 225, 255}, Color{255, 80, 160}, (double)i / (gs.size() - 1)));
    c.center(kBX, 2, kFrameW, "A LITTLE ARCADE CLASSIC", Color{95, 115, 155});
}
void drawBoard(Canvas& c, long long ms) {
    c.border(kBX, kBY, kFrameW, kGridH + 2, Color{0, 215, 245}, Color{6, 10, 24});
    for (int y = 0; y < kGridH; ++y)
        for (int x = 0; x < kGridW; ++x) {
            const Color back = ((x + y) & 1) ? Color{8, 12, 28} : Color{11, 16, 35};
            const int px = kBX + 1 + x * kCellW, py = kBY + 1 + y;
            c.set(px, py, " ", {}, back);
            c.set(px + 1, py, " ", {}, back);
        }
    for (const auto& s : stars)
        c.set(kBX + 1 + s.x * kCellW, kBY + 1 + s.y, "·", Color{45, 70, 110});
    const bool pulse = (ms / 220) % 2 == 0;
    const Color foodBack = pulse ? Color{82, 18, 48} : Color{48, 10, 30};
    const Color foodFore = pulse ? Color{255, 120, 165} : Color{255, 70, 125};
    const int fx = kBX + 1 + food.x * kCellW, fy = kBY + 1 + food.y;
    c.set(fx, fy, "●", foodFore, foodBack);
    c.set(fx + 1, fy, " ", {}, foodBack);
    for (std::size_t i = snake.size(); i-- > 0;) {
        const double t = snake.size() == 1 ? 1.0 : (double)i / (snake.size() - 1);
        Color body = lerp(Color{110, 255, 200}, Color{0, 130, 120}, t);
        if (i % 2 == 1) body = lerp(body, Color{255, 255, 255}, 0.07);
        const std::size_t fromTail = snake.size() - 1 - i;
        if (fromTail < 3) body = lerp(body, Color{0, 18, 22}, (3 - fromTail) * 0.10);
        const int px = kBX + 1 + snake[i].x * kCellW, py = kBY + 1 + snake[i].y;
        if (i == 0) {
            const auto face = headGlyphs(dir);
            const Color head{220, 255, 130};
            c.set(px, py, face.first, Color{25, 35, 5}, head);
            c.set(px + 1, py, face.second, Color{25, 35, 5}, head);
            continue;
        }
        int mask = dirBit(directionTo(snake[i], snake[i - 1]));
        if (i + 1 < snake.size()) mask |= dirBit(directionTo(snake[i], snake[i + 1]));
        const auto spine = spineGlyphs(mask);
        const Color shine = lerp(body, Color{235, 255, 220}, 0.55);
        c.set(px, py, spine.first, shine, body);
        c.set(px + 1, py, spine.second, shine, lerp(body, Color{255, 255, 255}, 0.04));
    }
}
void drawPanel(Canvas& c) {
    const int x = kPanelX, y = kBY, w = kPanelW, h = kGridH + 2;
    const Color back{8, 12, 28};
    c.border(x, y, w, h, Color{0, 190, 220}, back);
    c.text(x + 2, y + 1, "▌ STATUS", Color{255, 215, 100}, back);
    c.divider(x, y + 2, w, Color{0, 110, 145}, back);
    auto row = [&](int r, const std::string& label, const std::string& value, const Color& vc) {
        c.text(x + 2, y + r, label, Color{105, 135, 175}, back);
        c.text(x + w - 2 - (int)glyphs(value).size(), y + r, value, vc, back);
    };
    row(3, "SCORE", pad(score, 4), Color{255, 225, 110});
    row(4, "BEST", pad(best, 4), Color{255, 125, 175});
    row(5, "LEVEL", pad(level, 2), Color{120, 240, 255});
    row(6, "SPEED", speedName(), Color{165, 200, 255});
    c.divider(x, y + 7, w, Color{0, 110, 145}, back);
    c.text(x + 2, y + 8, "CONTROLS", Color{255, 215, 100}, back);
    c.text(x + 2, y + 9, "WASD / ARROWS", Color{145, 180, 225}, back);
    c.text(x + 2, y + 10, "SPACE   PAUSE", Color{145, 180, 225}, back);
    c.text(x + 2, y + 11, "R       RESTART", Color{145, 180, 225}, back);
    c.text(x + 2, y + 12, "Q       QUIT", Color{145, 180, 225}, back);
    c.divider(x, y + 13, w, Color{0, 110, 145}, back);
    c.text(x + 2, y + 14, "●  FOOD   +10", Color{255, 120, 165}, back);
    c.text(x + 2, y + 15, "★  LEVEL  +40", Color{120, 240, 255}, back);
    c.text(x + 2, y + 17, "STAY IN THE GRID", Color{80, 100, 140}, back);
}
void drawModal(Canvas& c, const std::string& head, const std::vector<std::string>& lines,
               const Color& accent) {
    const int w = 34, h = (int)lines.size() + 3;
    const int x = kBX + (kFrameW - w) / 2, y = kBY + (kGridH + 2 - h) / 2;
    const Color back{8, 12, 28};
    c.dimRect(kBX, kBY, kFrameW, kGridH + 2, Color{2, 4, 12}, 0.62);
    c.border(x, y, w, h, accent, back);
    c.center(x, y + 1, w, head, accent, back);
    c.divider(x, y + 2, w, lerp(accent, Color{0, 0, 0}, 0.5), back);
    for (std::size_t i = 0; i < lines.size(); ++i)
        c.center(x, y + 3 + (int)i, w, lines[i],
                 i + 1 == lines.size() ? Color{130, 160, 205} : Color{220, 235, 255}, back);
}
void draw(Canvas& c, long long ms) {
    drawTitle(c);
    drawBoard(c, ms);
    drawPanel(c);
    c.center(kBX, kBY + kGridH + 3, kFrameW,
             "WASD / ARROWS: MOVE    SPACE: PAUSE    R: RESTART    Q: QUIT", Color{110, 135, 175});
    if (mode == Mode::Paused) drawModal(c, "PAUSED", {"PRESS SPACE TO RESUME"}, Color{0, 225, 255});
    else if (mode == Mode::Over)
        drawModal(c, "GAME OVER",
                  {"SCORE " + pad(score, 4) + "    BEST " + pad(best, 4),
                   "PRESS [R] TO RESTART     [Q] TO QUIT"}, Color{255, 80, 150});
}

termios oldTermios{};
bool rawMode = false;
void initTerminal() {
    if (tcgetattr(STDIN_FILENO, &oldTermios) == 0) {
        termios t = oldTermios;
        t.c_lflag &= ~(ICANON | ECHO);
        t.c_cc[VMIN] = 0;
        t.c_cc[VTIME] = 0;
        if (tcsetattr(STDIN_FILENO, TCSANOW, &t) == 0) rawMode = true;
    }
}
void restoreTerminal() { if (rawMode) tcsetattr(STDIN_FILENO, TCSANOW, &oldTermios); }
Key readKey() {
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(STDIN_FILENO, &fds);
    timeval tv{0, 0};
    if (select(STDIN_FILENO + 1, &fds, nullptr, nullptr, &tv) <= 0) return Key::None;
    char b[3] = {0, 0, 0};
    const ssize_t n = read(STDIN_FILENO, b, sizeof(b));
    if (n <= 0) return Key::None;
    int c = b[0];
    if (n >= 3 && b[0] == '\033' && b[1] == '[') {
        switch (b[2]) {
            case 'A': return Key::Up;
            case 'B': return Key::Down;
            case 'C': return Key::Right;
            case 'D': return Key::Left;
            default: return Key::None;
        }
    }
    switch (c) {
        case 'w': case 'W': return Key::Up;
        case 's': case 'S': return Key::Down;
        case 'a': case 'A': return Key::Left;
        case 'd': case 'D': return Key::Right;
        case ' ': return Key::Pause;
        case 'r': case 'R': return Key::Restart;
        case 'q': case 'Q': case 27: return Key::Quit;
        default: return Key::None;
    }
}
#endif

}  // namespace

#if defined(_WIN32)
int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR, int cmdShow) {
    (void)hPrev;
#if defined(__MINGW32__)
    if (!initGdi()) return 1;
#endif
    WNDCLASSW wc{};
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = gui::wndProc;
    wc.hInstance = hInst;
    wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = L"SnakeNeonWindow";
    if (!RegisterClassW(&wc)) return 1;

    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT r{0, 0, gui::kWinW, gui::kWinH};
    AdjustWindowRect(&r, style, FALSE);
    const int w = r.right - r.left, h = r.bottom - r.top;
    const int sx = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
    const int sy = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;
    HWND hwnd = CreateWindowExW(0, L"SnakeNeonWindow", L"Snake // Neon", style,
                                sx, sy, w, h, nullptr, nullptr, hInst, nullptr);
    if (!hwnd) return 1;

    gui::fTitle = gui::makeFont(26, FW_BOLD);
    gui::fHud = gui::makeFont(18, FW_BOLD);
    gui::fNorm = gui::makeFont(15, FW_NORMAL);
    gui::fSmall = gui::makeFont(13, FW_NORMAL);

    best = loadBest();
    generateStars();
    resetGame();

    ShowWindow(hwnd, cmdShow);
    UpdateWindow(hwnd);

    MSG msg{};
    ULONGLONG last = GetTickCount64();
    double acc = 0.0;
    while (msg.message != WM_QUIT) {
        if (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        } else {
            const ULONGLONG now = GetTickCount64();
            double dt = (double)(now - last);
            last = now;
            if (dt > 200) dt = 200;
            if (mode == Mode::Playing) {
                acc += dt;
                const int tick = tickMs();
                while (acc >= tick && mode == Mode::Playing) { step(); acc -= tick; }
            } else {
                acc = 0.0;
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            Sleep(8);
        }
    }

    DeleteObject(gui::fTitle);
    DeleteObject(gui::fHud);
    DeleteObject(gui::fNorm);
    DeleteObject(gui::fSmall);
    return 0;
}
#else
int main() {
    initTerminal();
    std::printf("\033[?25l\033[2J\033[H");
    std::fflush(stdout);

    best = loadBest();
    generateStars();
    resetGame();

    using Clock = std::chrono::steady_clock;
    auto last = Clock::now();
    double acc = 0.0;
    while (mode != Mode::Quit) {
        const Key key = readKey();
        if (key != Key::None) {
            if (key == Key::Quit) break;
            if (key == Key::Restart) { resetGame(); acc = 0.0; }
            if (key == Key::Pause) {
                if (mode == Mode::Playing) mode = Mode::Paused;
                else if (mode == Mode::Paused) mode = Mode::Playing;
            }
            if (mode == Mode::Playing) {
                if (key == Key::Up && dir != Dir::Down) dir = Dir::Up;
                else if (key == Key::Down && dir != Dir::Up) dir = Dir::Down;
                else if (key == Key::Left && dir != Dir::Right) dir = Dir::Left;
                else if (key == Key::Right && dir != Dir::Left) dir = Dir::Right;
            }
        }
        const auto now = Clock::now();
        double dt = std::chrono::duration<double, std::milli>(now - last).count();
        last = now;
        if (dt > 200) dt = 200;
        if (mode == Mode::Playing) {
            acc += dt;
            const int tick = tickMs();
            while (acc >= tick && mode == Mode::Playing) { step(); acc -= tick; }
        }
        const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 now.time_since_epoch()).count();
        Canvas canvas;
        draw(canvas, ms);
        std::fputs(canvas.render().c_str(), stdout);
        std::fflush(stdout);
        std::this_thread::sleep_for(std::chrono::milliseconds(12));
    }
    std::printf("\033[2J\033[H\033[?25h");
    std::printf("  SNAKE // NEON  |  score %04d  best %04d\n\n", score, best);
    std::fflush(stdout);
    restoreTerminal();
    return 0;
}
#endif
