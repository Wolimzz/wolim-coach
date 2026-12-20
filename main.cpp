#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>
#include <gdiplus.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <string>
#include <vector>
#include <thread>
#include <mutex>
#include <atomic>
#include <sstream>
#include <iomanip>
#include <cmath>
#include <algorithm>
#include <random>

#include "chess_engine.h"
#include "openings.h"
#include "board_reader.h"
#include "window_finder.h"
#include "move_badges.h"
#include "stockfish_uci.h"

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

using namespace Gdiplus;

enum ControlIDs {
    ID_BTN_AUTO_WINDOW  = 100,
    ID_BTN_SELECT_BOARD = 101,
    ID_BTN_TRACK_TOGGLE = 102,
    ID_BTN_SYNC_NOW     = 103,
    ID_BTN_FLIP         = 104,
    ID_BTN_UNDO         = 105,
    ID_BTN_RESET        = 106,
    ID_CHK_STREAMPROOF  = 107,
    ID_CHK_TOPMOST      = 108,
    ID_LIST_OPENINGS    = 109,
    ID_EDIT_ELO         = 110,
    ID_BTN_APPLY_ELO    = 111,
    ID_COMBO_COLOR      = 112,
    ID_BTN_UPDATE       = 113,
    ID_LIST_HISTORY     = 114,
    ID_BTN_ANALYSIS     = 115,
    ID_BTN_PATCH_NOTES  = 116,
    ID_BTN_VS_AI        = 117,
    ID_BTN_HINT         = 118,
    ID_BTN_THREAT       = 119,
    ID_BTN_TRAINER      = 120,
    ID_EDIT_OPENSEARCH  = 121,
    ID_BTN_FAV_OPEN     = 122,
    ID_COMBO_CLOCK      = 123,
    ID_TIMER_TRACK      = 201,
    ID_TIMER_AI         = 202,
    ID_TIMER_CLOCK      = 203,
    WM_ENGINE_DONE      = WM_APP + 1
};

// Wolim Coach modern rounded deep-slate palette
static const COLORREF CLR_BG      = RGB(15, 19, 26);    // #0F131A
static const COLORREF CLR_SIDEBAR = RGB(11, 15, 21);    // #0B0F15
static const COLORREF CLR_PANEL   = RGB(22, 28, 38);    // #161C26
static const COLORREF CLR_CARD2   = RGB(30, 38, 51);    // #1E2633
static const COLORREF CLR_BORDER  = RGB(43, 54, 72);    // #2B3648
static const COLORREF CLR_TEXT    = RGB(238, 243, 250); // #EEF3FA
static const COLORREF CLR_MUTED   = RGB(148, 163, 184); // #94A3B8
static const COLORREF CLR_ACCENT  = RGB(59, 130, 246);  // #3B82F6
static const COLORREF CLR_GREEN   = RGB(16, 185, 129);  // #10B981
static const COLORREF CLR_AMBER   = RGB(245, 158, 11);  // #F59E0B
static const COLORREF CLR_RED     = RGB(239, 68, 68);   // #EF4444

struct LayoutMetrics {
    int cw = 1040;
    int ch = 640;
    int railW = 44;
    int topH = 34;
    int evalX = 54;
    int evalW = 22;
    int boardX = 84;
    int boardY = 62;
    int boardSize = 528;
    int sqSize = 66;
    int panelX = 630;
    int panelW = 396;
    int tabY = 44;
    int tabH = 30;
    int quickY = 80;
    int cardY = 114;
    int cardH = 260;
    int histY = 384;
    int histH = 244;
};

struct MoveEntry {
    chess::Move move;
    chess::UndoState undo;
    std::string uci;
    std::string san;
    badges::MoveClass badge = badges::MB_NONE;
    int cpLoss = 0;
    std::string bestAltSAN;
    int evalAfterWhiteCP = 0;
};

struct MistakeItem {
    chess::Board beforeBoard;
    std::string playedSAN;
    chess::Move bestMove;
    std::string bestSAN;
    int cpLoss = 0;
    int moveNum = 1;
    bool isWhite = true;
};

struct AppState {
    chess::Board board;
    std::vector<MoveEntry> history;
    std::vector<std::string> historyUCI;
    std::vector<MistakeItem> mistakes;
    int badgeCounts[badges::MB_COUNT]{};

    std::vector<chess::Opening> openings;
    std::vector<int> filteredOpenIdx;
    int selectedOpening = 0;
    std::wstring openingSearch;
    std::wstring favOpeningsCSV;

    // Hint & Threat state
    int hintStage = 0; // 0=off, 1=show piece square, 2=show full arrow
    chess::Move hintMove{};
    bool showThreat = false;
    chess::Move threatMove{};
    std::string threatSAN;

    // Mistake Trainer state
    bool trainerActive = false;
    int trainerIdx = 0;
    chess::Board savedGameBoard{};
    bool hasSavedBoard = false;

    // Clock state (seconds)
    int clockPreset = 0; // 0=Süresiz, 1=1+0, 2=3+2, 3=5+0, 4=10+0
    int whiteTimeSec = 300;
    int blackTimeSec = 300;
    int clockIncSec = 0;
    bool clockRunning = false;
    bool clockFlagShown = false;

    int activeTab = 0; // 0=Analiz, 1=Açılışlar, 2=Rapor, 3=Ayarlar
    int selectedPV = 0;
    int hoverRail = -1;
    int hoverTab = -1;
    int hoverPV = -1;
    bool trackingMouseLeave = false;

    int myColor = chess::WHITE;
    bool flipped = false;
    bool streamproof = true;
    bool topmost = true;
    bool tracking = false;
    bool regionSet = false;
    bool vsAIMode = false;
    bool aiPending = false;
    bool gameOverShown = false;
    RECT boardRegion{};

    int targetElo = 1200;
    int searchDepth = 3;

    // Selection
    int selectedSq = -1;
    std::vector<chess::Move> legalForSelected;

    // Last move highlight + badge
    int lastFrom = -1;
    int lastTo = -1;
    badges::MoveClass lastBadge = badges::MB_NONE;

    // Engine async results
    chess::Engine engine;
    uci::StockfishClient sf;
    bool useStockfish = false;
    std::mutex resMtx;
    uci::AnalysisResult latestAnalysis;
    chess::Engine::RankedMove eloPick{};
    bool hasEloPick = false;
    chess::Engine::RankedMove trapWarn{};
    bool hasTrapWarn = false;
    int latestWhiteCP = 0;
    int latestDepth = 0;
    bool latestIsMate = false;
    int latestMateIn = 0;
    std::atomic<uint64_t> searchGen{0};
    bool engineBusy = false;

    // Screen sync debounce
    std::vector<chess::Move> pendingSeq;
    int pendingCount = 0;
    int lastMismatch = -1;
    std::wstring statusText = L"Hazır — Pencere (Oto) ile bağla veya AI modunda oyna.";

    LayoutMetrics lm;
    std::mt19937 rng{12345};

    // Controls
    HWND hwnd = nullptr;
    HWND btnAutoWin = nullptr;
    HWND btnSelect = nullptr;
    HWND btnTrack = nullptr;
    HWND btnSyncNow = nullptr;
    HWND btnFlip = nullptr;
    HWND btnVsAI = nullptr;
    HWND btnUndo = nullptr;
    HWND btnReset = nullptr;
    HWND chkStreamproof = nullptr;
    HWND chkTopmost = nullptr;
    HWND comboColor = nullptr;
    HWND editElo = nullptr;
    HWND btnApplyElo = nullptr;
    HWND listOpenings = nullptr;
    HWND listHistory = nullptr;
    HWND btnAnalysis = nullptr;
    HWND btnHint = nullptr;
    HWND btnThreat = nullptr;
    HWND btnTrainer = nullptr;
    HWND editOpenSearch = nullptr;
    HWND btnFavOpen = nullptr;
    HWND comboClock = nullptr;
    HWND btnPatchNotes = nullptr;
    HWND btnUpdate = nullptr;
    HWND patchNotesWnd = nullptr;

    HFONT fontTitle = nullptr;
    HFONT fontBold = nullptr;
    HFONT fontBody = nullptr;
    HFONT fontSmall = nullptr;
    HFONT fontMono = nullptr;
    HBRUSH brushBg = nullptr;
    HBRUSH brushPanel = nullptr;
    HBRUSH brushCard2 = nullptr;
};

static AppState g;

static std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

static void applyStreamproof(HWND hwnd, bool enable) {
    SetWindowDisplayAffinity(hwnd, enable ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE);
}

static void applyTopmost(HWND hwnd, bool enable) {
    SetWindowPos(hwnd, enable ? HWND_TOPMOST : HWND_NOTOPMOST,
                 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

static std::wstring getConfigPath() {
    wchar_t exePath[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring dir(exePath);
    size_t slash = dir.find_last_of(L"\\/");
    if (slash != std::wstring::npos) dir = dir.substr(0, slash);
    return dir + L"\\config.ini";
}

static void saveConfig() {
    std::wstring path = getConfigPath();
    WritePrivateProfileStringW(L"Settings", L"Elo", std::to_wstring(g.targetElo).c_str(), path.c_str());
    WritePrivateProfileStringW(L"Settings", L"Color", g.myColor == chess::BLACK ? L"1" : L"0", path.c_str());
    WritePrivateProfileStringW(L"Settings", L"Streamproof", g.streamproof ? L"1" : L"0", path.c_str());
    WritePrivateProfileStringW(L"Settings", L"Topmost", g.topmost ? L"1" : L"0", path.c_str());
    WritePrivateProfileStringW(L"Settings", L"VsAI", g.vsAIMode ? L"1" : L"0", path.c_str());
    WritePrivateProfileStringW(L"Settings", L"ClockPreset", std::to_wstring(g.clockPreset).c_str(), path.c_str());
    WritePrivateProfileStringW(L"Settings", L"FavOpenings", g.favOpeningsCSV.c_str(), path.c_str());
    if (g.hwnd && !IsIconic(g.hwnd)) {
        RECT wr{};
        if (GetWindowRect(g.hwnd, &wr)) {
            int w = wr.right - wr.left;
            int h = wr.bottom - wr.top;
            if (w >= 760 && h >= 500) {
                WritePrivateProfileStringW(L"Settings", L"WinX", std::to_wstring(wr.left).c_str(), path.c_str());
                WritePrivateProfileStringW(L"Settings", L"WinY", std::to_wstring(wr.top).c_str(), path.c_str());
                WritePrivateProfileStringW(L"Settings", L"WinW", std::to_wstring(w).c_str(), path.c_str());
                WritePrivateProfileStringW(L"Settings", L"WinH", std::to_wstring(h).c_str(), path.c_str());
            }
        }
    }
}

static void loadConfig(int& outX, int& outY, int& outW, int& outH) {
    std::wstring path = getConfigPath();
    g.targetElo = std::clamp((int)GetPrivateProfileIntW(L"Settings", L"Elo", 1200, path.c_str()), 200, 3200);
    int clr = (int)GetPrivateProfileIntW(L"Settings", L"Color", 0, path.c_str());
    g.myColor = (clr == 1) ? chess::BLACK : chess::WHITE;
    g.flipped = (g.myColor == chess::BLACK);
    g.streamproof = GetPrivateProfileIntW(L"Settings", L"Streamproof", 1, path.c_str()) != 0;
    g.topmost = GetPrivateProfileIntW(L"Settings", L"Topmost", 1, path.c_str()) != 0;
    g.vsAIMode = GetPrivateProfileIntW(L"Settings", L"VsAI", 0, path.c_str()) != 0;
    g.clockPreset = std::clamp((int)GetPrivateProfileIntW(L"Settings", L"ClockPreset", 0, path.c_str()), 0, 4);
    wchar_t favBuf[512]{};
    GetPrivateProfileStringW(L"Settings", L"FavOpenings", L"", favBuf, 512, path.c_str());
    g.favOpeningsCSV = favBuf;
    outX = (int)GetPrivateProfileIntW(L"Settings", L"WinX", CW_USEDEFAULT, path.c_str());
    outY = (int)GetPrivateProfileIntW(L"Settings", L"WinY", CW_USEDEFAULT, path.c_str());
    outW = (int)GetPrivateProfileIntW(L"Settings", L"WinW", 0, path.c_str());
    outH = (int)GetPrivateProfileIntW(L"Settings", L"WinH", 0, path.c_str());
}

static std::wstring formatScore(bool isMate, int mateIn, int whiteCP) {
    if (isMate) {
        return (mateIn > 0 ? L"+M" : L"-M") + std::to_wstring(std::abs(mateIn));
    }
    std::wostringstream oss;
    oss << std::showpos << std::fixed << std::setprecision(2) << (whiteCP / 100.0);
    return oss.str();
}

static std::wstring formatCount(uint64_t n) {
    std::wostringstream oss;
    oss << std::fixed << std::setprecision(n >= 1000000 ? 2 : 1);
    if (n >= 1000000) oss << (n / 1000000.0) << L"M";
    else if (n >= 1000) oss << (n / 1000.0) << L"k";
    else oss << n;
    return oss.str();
}

static double computeAccuracy(int color) {
    double sumLoss = 0.0;
    int count = 0;
    for (size_t i = 0; i < g.history.size(); ++i) {
        int mover = (i % 2 == 0) ? chess::WHITE : chess::BLACK;
        if (mover != color) continue;
        sumLoss += std::min(1000, std::max(0, g.history[i].cpLoss));
        count++;
    }
    if (count == 0) return 100.0;
    double avgLoss = sumLoss / double(count);
    double acc = 103.1668 * std::exp(-0.04354 * avgLoss / 10.0) - 3.1669;
    return std::clamp(acc, 0.0, 100.0);
}

static bool isFavOpening(const std::wstring& eco) {
    return !eco.empty() && g.favOpeningsCSV.find(eco) != std::wstring::npos;
}

static void toggleFavOpening(const std::wstring& eco) {
    if (eco.empty()) return;
    std::wstring token = eco + L",";
    size_t pos = g.favOpeningsCSV.find(token);
    if (pos != std::wstring::npos) g.favOpeningsCSV.erase(pos, token.size());
    else g.favOpeningsCSV += token;
    saveConfig();
}

static void getOpeningWDL(const std::wstring& eco, int& wPct, int& dPct, int& bPct) {
    if (eco == L"C50") { wPct = 39; dPct = 32; bPct = 29; }
    else if (eco == L"C60") { wPct = 40; dPct = 34; bPct = 26; }
    else if (eco == L"D06") { wPct = 41; dPct = 35; bPct = 24; }
    else if (eco == L"D02") { wPct = 38; dPct = 33; bPct = 29; }
    else if (eco == L"B20") { wPct = 36; dPct = 30; bPct = 34; }
    else if (eco == L"E00") { wPct = 42; dPct = 35; bPct = 23; }
    else if (eco == L"C44") { wPct = 39; dPct = 31; bPct = 30; }
    else if (eco == L"A10") { wPct = 38; dPct = 36; bPct = 26; }
    else if (eco == L"A04") { wPct = 37; dPct = 37; bPct = 26; }
    else if (eco == L"C25") { wPct = 41; dPct = 27; bPct = 32; }
    else if (eco == L"C00") { wPct = 37; dPct = 31; bPct = 32; }
    else if (eco == L"B10" || eco == L"B12") { wPct = 36; dPct = 34; bPct = 30; }
    else if (eco == L"E60") { wPct = 38; dPct = 28; bPct = 34; }
    else if (eco == L"D30" || eco == L"D37") { wPct = 37; dPct = 37; bPct = 26; }
    else { wPct = 38; dPct = 33; bPct = 29; }
}

static void applyClockPreset(int preset, bool resetTime) {
    g.clockPreset = std::clamp(preset, 0, 4);
    static const int baseSec[5] = { 0, 60, 180, 300, 600 };
    static const int incSec[5]  = { 0, 0,  2,   0,   0 };
    g.clockIncSec = incSec[g.clockPreset];
    if (resetTime) {
        g.whiteTimeSec = baseSec[g.clockPreset];
        g.blackTimeSec = baseSec[g.clockPreset];
        g.clockRunning = (g.clockPreset > 0);
        g.clockFlagShown = false;
    }
}

static std::wstring formatClockMMSS(int sec) {
    sec = std::max(0, sec);
    int m = sec / 60, s = sec % 60;
    std::wostringstream oss;
    oss << m << L":" << std::setw(2) << std::setfill(L'0') << s;
    return oss.str();
}

static void refreshOpeningsList() {
    if (!g.listOpenings) return;
    SendMessageW(g.listOpenings, LB_RESETCONTENT, 0, 0);
    g.filteredOpenIdx.clear();
    std::wstring q = g.openingSearch;
    std::transform(q.begin(), q.end(), q.begin(), ::towlower);

    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < (int)g.openings.size(); ++i) {
            bool fav = isFavOpening(g.openings[i].eco);
            if ((pass == 0 && !fav) || (pass == 1 && fav)) continue;
            if (!q.empty()) {
                std::wstring nm = std::wstring(g.openings[i].eco) + L" " + g.openings[i].name + L" " + g.openings[i].style;
                std::transform(nm.begin(), nm.end(), nm.begin(), ::towlower);
                if (nm.find(q) == std::wstring::npos) continue;
            }
            g.filteredOpenIdx.push_back(i);
            std::wstring row = (fav ? L"★ " : L"   ") + std::wstring(g.openings[i].eco) + L"  " + g.openings[i].name;
            SendMessageW(g.listOpenings, LB_ADDSTRING, 0, (LPARAM)row.c_str());
        }
    }
    if (!g.filteredOpenIdx.empty()) {
        int selPos = 0;
        for (int i = 0; i < (int)g.filteredOpenIdx.size(); ++i) {
            if (g.filteredOpenIdx[i] == g.selectedOpening) { selPos = i; break; }
        }
        g.selectedOpening = g.filteredOpenIdx[selPos];
        SendMessageW(g.listOpenings, LB_SETCURSEL, selPos, 0);
    }
}

static void reloadOpeningsForColor() {
    g.openings = (g.myColor == chess::BLACK) ? chess::getTop10BlackDefenses() : chess::getTop10WhiteOpenings();
    g.selectedOpening = 0;
    refreshOpeningsList();
}

static void computeThreatNow() {
    g.threatMove = {};
    g.threatSAN.clear();
    chess::Board nullB = g.board;
    if (nullB.inCheck(nullB.turn)) return;
    nullB.turn = 1 - nullB.turn;
    nullB.epSquare = -1;
    chess::Engine eng;
    auto res = eng.search(nullB, 2);
    if (!res.bestMove.isNull()) {
        g.threatMove = res.bestMove;
        chess::Board tmp = nullB;
        g.threatSAN = tmp.moveToSAN(res.bestMove);
    }
}

static void refreshHistoryList() {
    if (!g.listHistory) return;
    SendMessageW(g.listHistory, LB_RESETCONTENT, 0, 0);
    for (size_t i = 0; i < g.history.size(); i += 2) {
        int moveNum = int(i / 2) + 1;
        std::wstring wPart = utf8ToWide(g.history[i].san);
        if (g.history[i].badge != badges::MB_NONE) wPart += badges::badgeShortText(g.history[i].badge);
        std::wstring bPart = L"";
        if (i + 1 < g.history.size()) {
            bPart = utf8ToWide(g.history[i + 1].san);
            if (g.history[i + 1].badge != badges::MB_NONE) bPart += badges::badgeShortText(g.history[i + 1].badge);
        }
        std::wostringstream oss;
        oss << std::setw(2) << moveNum << L".  " << std::left << std::setw(14) << wPart << bPart;
        SendMessageW(g.listHistory, LB_ADDSTRING, 0, (LPARAM)oss.str().c_str());
    }
    int cnt = (int)SendMessageW(g.listHistory, LB_GETCOUNT, 0, 0);
    if (cnt > 0) {
        SendMessageW(g.listHistory, LB_SETCURSEL, cnt - 1, 0);
        SendMessageW(g.listHistory, LB_SETTOPINDEX, std::max(0, cnt - 6), 0);
    }
}

static void showAnalysisSummary(HWND hwnd) {
    double wAcc = computeAccuracy(chess::WHITE);
    double bAcc = computeAccuracy(chess::BLACK);
    int wInacc = 0, wMist = 0, wBlund = 0, wMiss = 0;
    int bInacc = 0, bMist = 0, bBlund = 0, bMiss = 0;
    int worstIdx = -1, worstLoss = 0;
    for (size_t i = 0; i < g.history.size(); ++i) {
        bool isW = (i % 2 == 0);
        auto b = g.history[i].badge;
        if (b == badges::MB_INACCURACY) { (isW ? wInacc : bInacc)++; }
        else if (b == badges::MB_MISTAKE) { (isW ? wMist : bMist)++; }
        else if (b == badges::MB_BLUNDER) { (isW ? wBlund : bBlund)++; }
        else if (b == badges::MB_MISS) { (isW ? wMiss : bMiss)++; }
        if (g.history[i].cpLoss > worstLoss) {
            worstLoss = g.history[i].cpLoss;
            worstIdx = (int)i;
        }
    }
    std::wostringstream oss;
    oss << std::fixed << std::setprecision(1);
    oss << L"Motor: " << ((g.useStockfish && g.targetElo > 1800) ? L"Stockfish UCI" : L"Wolimz Engine (Human)") << L"\n";
    oss << L"Toplam Hamle: " << g.history.size() << L"\n\n";
    oss << L"BEYAZ Doğruluk: %" << wAcc << L"\n";
    oss << L"  ?! Belirsiz: " << wInacc << L"  •  ? Hata: " << wMist << L"  •  × Kaçan: " << wMiss << L"  •  ?? Büyük: " << wBlund << L"\n\n";
    oss << L"SİYAH Doğruluk: %" << bAcc << L"\n";
    oss << L"  ?! Belirsiz: " << bInacc << L"  •  ? Hata: " << bMist << L"  •  × Kaçan: " << bMiss << L"  •  ?? Büyük: " << bBlund << L"\n";
    if (worstIdx >= 0 && worstLoss >= 30) {
        const auto& we = g.history[worstIdx];
        oss << L"\nEn Büyük Hata: " << (worstIdx / 2 + 1) << (worstIdx % 2 == 0 ? L". " : L"... ")
            << utf8ToWide(we.san) << L" (-" << (worstLoss / 100.0) << L" puan)";
        if (!we.bestAltSAN.empty()) {
            oss << L"\nDaha iyi hamle: " << utf8ToWide(we.bestAltSAN);
        }
    }
    MessageBoxW(hwnd, oss.str().c_str(), L"Oyun Analizi & Doğruluk Raporu", MB_OK | MB_ICONINFORMATION);
}

static const wchar_t* getPatchNotesText() {
    return
        L"ChessCoach (by Wolimz) — Güncelleme Notları\r\n"
        L"====================================================\r\n\r\n"
        L"[v6.0 — Modern Stockfish Arayüzü]\r\n"
        L"  • Tamamen özgün, modern koyu slate arayüz tasarlandı.\r\n"
        L"  • Sol ince ikon menüsü ve sağda sekmeli panel (Analiz / Açılışlar / Rapor / Ayarlar).\r\n"
        L"  • Gerçek Stockfish UCI entegrasyonu (MultiPV 3, canlı Depth / Nodes / NPS hız göstergesi).\r\n"
        L"  • Stockfish otomatik yolu: yanındaki stockfish.exe veya Downloads\\Compressed\\stockfish.\r\n"
        L"  • Modern arduvaz-mavi tahta, şah tehdidinde kırmızı glow ve dikey eval çubuğu.\r\n"
        L"  • Analiz kartındaki 3 varyant satırına tıklayarak hamle okunu önizleyebilme.\r\n"
        L"  • Alt bölümde açılış adı başlıklı, kaydırılabilir yan yana SAN hamle geçmişi.\r\n\r\n"
        L"[v5.2]\r\n"
        L"  • Patch Notes penceresi, Top 10 Siyah Savunma, canlı doğruluk (%) raporu.\r\n"
        L"  • Genişletilmiş config.ini kaydı (Elo, Renk, Streamproof, Üstte Tut, pencere boyutu).\r\n\r\n"
        L"[v5.0 - v5.1]\r\n"
        L"  • Tek ana EXE yapısı, Update butonu, by Wolimz imzası.\r\n"
        L"  • Elo / Rank sistemi (200–3000) ve 11 adet Chess.com tarzı hamle rozeti (!!, !, !?, Kitap, En İyi, İyi, ?!, ?, ×, \?\?).\r\n"
        L"  • Açılış öncelikli ok sistemi (önce yalnızca sarı açılış oku, sonra yeşil taktik + kırmızı uyarı).\r\n";
}

static LRESULT CALLBACK PatchNotesWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    static HWND hEdit = nullptr;
    static HWND hClose = nullptr;
    switch (msg) {
        case WM_CREATE: {
            HINSTANCE hi = GetModuleHandleW(nullptr);
            hEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", getPatchNotesText(),
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                12, 12, 496, 336, hwnd, (HMENU)3001, hi, nullptr);
            hClose = CreateWindowW(L"BUTTON", L"Kapat",
                WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                428, 358, 80, 26, hwnd, (HMENU)IDOK, hi, nullptr);
            SendMessageW(hEdit, WM_SETFONT, (WPARAM)g.fontSmall, TRUE);
            SendMessageW(hClose, WM_SETFONT, (WPARAM)g.fontSmall, TRUE);
            BOOL dark = TRUE;
            DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
            applyStreamproof(hwnd, g.streamproof);
            return 0;
        }
        case WM_SIZE: {
            int cw = LOWORD(lp), ch = HIWORD(lp);
            if (hEdit) MoveWindow(hEdit, 12, 12, std::max(100, cw - 24), std::max(80, ch - 58), TRUE);
            if (hClose) MoveWindow(hClose, cw - 92, ch - 36, 80, 26, TRUE);
            return 0;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT: {
            HDC hdc = (HDC)wp;
            SetBkColor(hdc, CLR_PANEL);
            SetTextColor(hdc, CLR_TEXT);
            return (LRESULT)g.brushPanel;
        }
        case WM_CTLCOLORBTN: {
            HDC hdc = (HDC)wp;
            SetBkColor(hdc, CLR_BG);
            SetTextColor(hdc, CLR_TEXT);
            return (LRESULT)g.brushBg;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL) {
                DestroyWindow(hwnd);
                return 0;
            }
            break;
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            hEdit = nullptr;
            hClose = nullptr;
            g.patchNotesWnd = nullptr;
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void showPatchNotesWindow(HWND owner) {
    if (g.patchNotesWnd && IsWindow(g.patchNotesWnd)) {
        ShowWindow(g.patchNotesWnd, SW_RESTORE);
        SetForegroundWindow(g.patchNotesWnd);
        return;
    }
    static bool registered = false;
    const wchar_t* cls = L"ChessCoachPatchNotesCls";
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = PatchNotesWndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = g.brushBg;
        wc.lpszClassName = cls;
        RegisterClassExW(&wc);
        registered = true;
    }
    RECT pr{}; GetWindowRect(owner, &pr);
    int w = 540, h = 430;
    int x = pr.left + ((pr.right - pr.left) - w) / 2;
    int y = pr.top + ((pr.bottom - pr.top) - h) / 2;
    g.patchNotesWnd = CreateWindowExW(
        WS_EX_TOOLWINDOW, cls, L"Patch Notes — Wolim Coach (by Wolimz)",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME,
        std::max(0, x), std::max(0, y), w, h,
        owner, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (g.patchNotesWnd) {
        if (g.topmost) applyTopmost(g.patchNotesWnd, true);
        ShowWindow(g.patchNotesWnd, SW_SHOW);
        UpdateWindow(g.patchNotesWnd);
    }
}

static void computeLayout(int cw, int ch) {
    g.lm.cw = cw;
    g.lm.ch = ch;
    g.lm.railW = 44;
    g.lm.topH = 34;
    g.lm.evalX = g.lm.railW + 10;
    g.lm.evalW = 24;
    g.lm.boardX = g.lm.evalX + g.lm.evalW + 10;
    g.lm.boardY = g.lm.topH + 26;

    int minPanelW = 330;
    int maxBoardW = std::max(264, cw - g.lm.boardX - minPanelW - 24);
    int maxBoardH = std::max(264, ch - g.lm.boardY - 46);
    int rawSize = std::min(maxBoardW, maxBoardH);
    g.lm.sqSize = std::max(33, rawSize / 8);
    g.lm.boardSize = g.lm.sqSize * 8;

    g.lm.panelX = g.lm.boardX + g.lm.boardSize + 14;
    g.lm.panelW = std::max(300, cw - g.lm.panelX - 12);

    g.lm.tabY = g.lm.topH + 8;
    g.lm.tabH = 30;
    g.lm.quickY = g.lm.tabY + g.lm.tabH + 8;
    g.lm.cardY = g.lm.quickY + 32;
    int availRight = std::max(260, ch - g.lm.cardY - 12);
    g.lm.cardH = std::clamp(int(availRight * 0.56), 205, 290);
    g.lm.histY = g.lm.cardY + g.lm.cardH + 10;
    g.lm.histH = std::max(120, ch - g.lm.histY - 12);
}

static void updateTabVisibility() {
    if (!g.hwnd || !g.listOpenings) return;
    bool tOpen = (g.activeTab == 1);
    bool tRep  = (g.activeTab == 2);
    bool tSet  = (g.activeTab == 3);

    ShowWindow(g.editOpenSearch, tOpen ? SW_SHOW : SW_HIDE);
    ShowWindow(g.btnFavOpen,     tOpen ? SW_SHOW : SW_HIDE);
    ShowWindow(g.listOpenings,   tOpen ? SW_SHOW : SW_HIDE);

    ShowWindow(g.btnTrainer,     tRep  ? SW_SHOW : SW_HIDE);
    ShowWindow(g.btnAnalysis,    tRep  ? SW_SHOW : SW_HIDE);

    ShowWindow(g.comboColor,     tSet ? SW_SHOW : SW_HIDE);
    ShowWindow(g.editElo,        tSet ? SW_SHOW : SW_HIDE);
    ShowWindow(g.btnApplyElo,    tSet ? SW_SHOW : SW_HIDE);
    ShowWindow(g.comboClock,     tSet ? SW_SHOW : SW_HIDE);
    ShowWindow(g.chkStreamproof, tSet ? SW_SHOW : SW_HIDE);
    ShowWindow(g.chkTopmost,     tSet ? SW_SHOW : SW_HIDE);
}

static void layoutControls() {
    if (!g.hwnd || !g.btnAutoWin) return;
    int px = g.lm.panelX;
    int pw = g.lm.panelW;

    // Top bar compact buttons: Patch Notes & Update
    MoveWindow(g.btnPatchNotes, g.lm.cw - 150, 6, 78, 22, TRUE);
    MoveWindow(g.btnUpdate,     g.lm.cw - 68,  6, 58, 22, TRUE);

    // Quick Action Bar (always visible right under tabs): Oto, Elle, Takip, Senkron, AI, Çevir
    int qy = g.lm.quickY;
    int gap = 4;
    int nBtn = 6;
    int baseW = (pw - gap * (nBtn - 1)) / nBtn;
    int w1 = baseW + 14;
    int w2 = baseW - 2;
    int w3 = baseW + 4;
    int w4 = baseW - 4;
    int w5 = baseW + 2;
    int w6 = pw - (w1 + w2 + w3 + w4 + w5 + gap * (nBtn - 1));
    int cx = px;
    MoveWindow(g.btnAutoWin, cx, qy, w1, 26, TRUE); cx += w1 + gap;
    MoveWindow(g.btnSelect,  cx, qy, w2, 26, TRUE); cx += w2 + gap;
    MoveWindow(g.btnTrack,   cx, qy, w3, 26, TRUE); cx += w3 + gap;
    MoveWindow(g.btnSyncNow, cx, qy, w4, 26, TRUE); cx += w4 + gap;
    MoveWindow(g.btnVsAI,    cx, qy, w5, 26, TRUE); cx += w5 + gap;
    MoveWindow(g.btnFlip,    cx, qy, std::max(40, w6), 26, TRUE);

    MoveWindow(g.editOpenSearch, px + 10, g.lm.cardY + 28, pw - 58, 22, TRUE);
    MoveWindow(g.btnFavOpen,     px + pw - 42, g.lm.cardY + 27, 32, 24, TRUE);
    MoveWindow(g.listOpenings,   px + 10, g.lm.cardY + 54, pw - 20, std::max(60, g.lm.cardH - 128), TRUE);

    MoveWindow(g.btnTrainer,     px + 10, g.lm.cardY + g.lm.cardH - 35, 134, 26, TRUE);
    MoveWindow(g.btnAnalysis,    px + pw - 120, g.lm.cardY + g.lm.cardH - 35, 110, 26, TRUE);

    int sy = g.lm.cardY + 34;
    MoveWindow(g.comboColor,     px + 14, sy, 142, 120, TRUE);
    MoveWindow(g.editElo,        px + 196, sy, 60, 24, TRUE);
    MoveWindow(g.btnApplyElo,    px + 262, sy, std::max(56, pw - 276), 24, TRUE);
    MoveWindow(g.comboClock,     px + 14, sy + 32, 142, 130, TRUE);
    MoveWindow(g.chkStreamproof, px + 14, sy + 64, 168, 22, TRUE);
    MoveWindow(g.chkTopmost,     px + 190, sy + 64, 120, 22, TRUE);

    int hy = g.lm.histY;
    int hh = g.lm.histH;
    MoveWindow(g.listHistory, px + 10, hy + 30, pw - 20, std::max(50, hh - 70), TRUE);

    int navY = hy + hh - 33;
    int ngap = 5;
    int nbw = (pw - 20 - ngap * 3) / 4;
    MoveWindow(g.btnHint,   px + 10, navY, nbw, 25, TRUE);
    MoveWindow(g.btnThreat, px + 10 + (nbw + ngap), navY, nbw, 25, TRUE);
    MoveWindow(g.btnReset,  px + 10 + (nbw + ngap) * 2, navY, nbw, 25, TRUE);
    MoveWindow(g.btnUndo,   px + 10 + (nbw + ngap) * 3, navY, pw - 20 - (nbw + ngap) * 3, 25, TRUE);

    updateTabVisibility();
}

static void pickEloAndTrap(const std::vector<chess::Engine::RankedMove>& ranked, const chess::Board& snap) {
    g.hasEloPick = false;
    g.hasTrapWarn = false;
    if (ranked.empty()) return;

    int elo = std::clamp(g.targetElo, 200, 3200);
    int bestCP = ranked[0].scoreCP;
    int chosen = 0;

    if (elo <= 1800 || !g.useStockfish) {
        chosen = chess::Engine::pickHumanMoveIndex(ranked, snap, elo, g.rng);
    } else if (elo < 2300 && ranked.size() > 1) {
        double maxNoiseCP = (elo >= 2100) ? 18.0 : 32.0;
        std::vector<double> weights;
        double wSum = 0.0;
        int candN = std::min<int>(4, (int)ranked.size());
        for (int i = 0; i < candN; ++i) {
            double loss = std::max(0, bestCP - ranked[i].scoreCP);
            double w = (loss > maxNoiseCP * 2.2) ? 0.0 : std::exp(-loss / maxNoiseCP);
            weights.push_back(w);
            wSum += w;
        }
        if (wSum > 0.0) {
            std::uniform_real_distribution<double> dist(0.0, wSum);
            double r = dist(g.rng), acc = 0.0;
            for (int i = 0; i < candN; ++i) {
                acc += weights[i];
                if (r <= acc) { chosen = i; break; }
            }
        }
    }
    g.eloPick = ranked[std::clamp(chosen, 0, (int)ranked.size() - 1)];
    g.hasEloPick = true;

    for (size_t i = 1; i < ranked.size(); ++i) {
        int loss = bestCP - ranked[i].scoreCP;
        if (loss >= 130 && loss <= 950) {
            g.trapWarn = ranked[i];
            g.hasTrapWarn = true;
            break;
        }
    }
}

static void startEngineSearch() {
    uint64_t gen = ++g.searchGen;
    g.engine.stopFlag.store(true);
    chess::Board snap = g.board;
    int targetElo = g.targetElo;
    bool useSF = g.useStockfish && (targetElo > 1800);
    int localDepth = (targetElo < 600) ? 1 : (targetElo < 1100) ? 2 : (targetElo < 1550) ? 3 : 4;
    g.engineBusy = true;

    std::thread([snap, localDepth, targetElo, useSF, gen]() {
        Sleep(8);
        if (gen != g.searchGen.load()) return;

        uci::AnalysisResult res;
        bool okSF = false;
        if (useSF) {
            okSF = g.sf.analyzeFull(snap, targetElo, 420, res);
        }
        if (!okSF) {
            DWORD t0 = GetTickCount();
            res = uci::AnalysisResult{};
            res.fromStockfish = false;
            res.depth = localDepth;
            chess::Engine localEngine;
            res.ranked = localEngine.searchMulti(snap, localDepth, 14);
            DWORD dt = std::max<DWORD>(1, GetTickCount() - t0);
            res.nodes = (uint64_t)std::max(0, localEngine.nodes);
            res.nps = (res.nodes * 1000ULL) / dt;
            int maxPV = std::min<int>(3, (int)res.ranked.size());
            for (int i = 0; i < maxPV; ++i) {
                uci::PVLine pl;
                pl.depth = localDepth;
                pl.scoreCP = res.ranked[i].scoreCP;
                pl.scoreWhiteCP = res.ranked[i].scoreWhiteCP;
                pl.firstMove = res.ranked[i].move;
                pl.firstUCI = res.ranked[i].move.toUCI();
                pl.firstSAN = res.ranked[i].san;
                std::string fullPV;
                for (size_t k = 0; k < res.ranked[i].pvSAN.size(); ++k) {
                    if (k > 0) fullPV += " ";
                    fullPV += res.ranked[i].pvSAN[k];
                }
                pl.pvSAN = fullPV.empty() ? res.ranked[i].san : fullPV;
                if (std::abs(pl.scoreWhiteCP) > 40000) {
                    pl.isMate = true;
                    int d = 50000 - std::abs(pl.scoreWhiteCP);
                    pl.mateIn = (d + 1) / 2;
                    if (pl.scoreWhiteCP < 0) pl.mateIn = -pl.mateIn;
                }
                res.lines.push_back(pl);
            }
        }
        if (gen != g.searchGen.load()) return;

        {
            std::lock_guard<std::mutex> lk(g.resMtx);
            g.latestAnalysis = res;
            g.selectedPV = 0;
            if (!res.ranked.empty()) {
                g.latestWhiteCP = res.ranked[0].scoreWhiteCP;
                g.latestDepth = res.depth;
                if (std::abs(g.latestWhiteCP) > 40000) {
                    g.latestIsMate = true;
                    int dist = 50000 - std::abs(g.latestWhiteCP);
                    g.latestMateIn = (dist + 1) / 2;
                    if (g.latestWhiteCP < 0) g.latestMateIn = -g.latestMateIn;
                } else {
                    g.latestIsMate = false;
                    g.latestMateIn = 0;
                }
            }
            pickEloAndTrap(res.ranked, snap);
        }
        PostMessageW(g.hwnd, WM_ENGINE_DONE, (WPARAM)gen, 0);
    }).detach();
}

static void recountBadges() {
    for (int i = 0; i < badges::MB_COUNT; ++i) g.badgeCounts[i] = 0;
    for (const auto& e : g.history) {
        if (e.badge >= 0 && e.badge < badges::MB_COUNT) g.badgeCounts[e.badge]++;
    }
}

static void commitMoveBatch(const std::vector<chess::Move>& moves, bool fromScreen) {
    if (moves.empty()) return;

    std::wstring lastMovesStr;
    for (size_t i = 0; i < moves.size(); ++i) {
        const auto& m = moves[i];
        chess::Board beforeBoard = g.board;
        std::string san = g.board.moveToSAN(m);
        std::string uci = m.toUCI();

        std::vector<chess::Engine::RankedMove> preRanked;
        {
            std::lock_guard<std::mutex> lk(g.resMtx);
            if (i == 0 && !g.latestAnalysis.ranked.empty()) preRanked = g.latestAnalysis.ranked;
        }
        if (preRanked.empty()) {
            chess::Engine quickEng;
            preRanked = quickEng.searchMulti(beforeBoard, 2, 6);
        }

        chess::UndoState u;
        g.board.makeMove(m, u);
        g.historyUCI.push_back(uci);

        int bestCP = preRanked.empty() ? 0 : preRanked[0].scoreCP;
        int playedCP = bestCP;
        bool foundInRanked = false;
        for (const auto& rm : preRanked) {
            if (rm.move == m) { playedCP = rm.scoreCP; foundInRanked = true; break; }
        }
        if (!foundInRanked) {
            chess::Engine quickAfter;
            auto afterRes = quickAfter.search(g.board, 2);
            playedCP = (beforeBoard.turn == chess::WHITE) ? afterRes.scoreWhiteCP : -afterRes.scoreWhiteCP;
        }

        int cpLoss = std::max(0, bestCP - playedCP);
        std::string bestAltSAN;
        if (!preRanked.empty() && !(preRanked[0].move == m) && cpLoss >= 30) {
            bestAltSAN = preRanked[0].san;
        }

        badges::MoveClass cls = badges::classifyMove(beforeBoard, m, preRanked, playedCP, g.historyUCI, g.openings);
        if (cls == badges::MB_BOOK) cpLoss = 0;

        int afterWhiteCP = (beforeBoard.turn == chess::WHITE) ? playedCP : -playedCP;
        g.history.push_back({m, u, uci, san, cls, cpLoss, bestAltSAN, afterWhiteCP});
        if (cpLoss >= 90 && !preRanked.empty() && !(preRanked[0].move == m)) {
            MistakeItem mi;
            mi.beforeBoard = beforeBoard;
            mi.playedSAN = san;
            mi.bestMove = preRanked[0].move;
            mi.bestSAN = preRanked[0].san;
            mi.cpLoss = cpLoss;
            mi.moveNum = beforeBoard.fullmove;
            mi.isWhite = (beforeBoard.turn == chess::WHITE);
            g.mistakes.push_back(mi);
        }
        if (g.clockPreset > 0 && g.clockIncSec > 0) {
            if (beforeBoard.turn == chess::WHITE) g.whiteTimeSec += g.clockIncSec;
            else g.blackTimeSec += g.clockIncSec;
        }
        g.hintStage = 0;
        g.showThreat = false;
        g.lastFrom = m.from;
        g.lastTo = m.to;
        g.lastBadge = cls;

        if (i) lastMovesStr += L" ";
        lastMovesStr += utf8ToWide(san);
    }

    recountBadges();
    refreshHistoryList();
    g.selectedSq = -1;
    g.legalForSelected.clear();
    g.pendingSeq.clear();
    g.pendingCount = 0;

    if (fromScreen) {
        g.statusText = (moves.size() == 1 ? L"Algılandı: " : L"Senkronlandı: ") +
                       lastMovesStr + L"  [" + badges::badgeNameTR(g.lastBadge) + L"]";
    } else {
        g.statusText = L"Hamle: " + lastMovesStr + L"  [" + badges::badgeNameTR(g.lastBadge) + L"]";
    }

    startEngineSearch();
    InvalidateRect(g.hwnd, nullptr, FALSE);
}

static bool checkGameOver() {
    auto legal = g.board.genLegal();
    if (!legal.empty()) {
        g.gameOverShown = false;
        return false;
    }
    bool chk = g.board.inCheck(g.board.turn);
    if (chk) {
        std::wstring winner = (g.board.turn == chess::WHITE) ? L"Siyah" : L"Beyaz";
        g.statusText = L"ŞAH MAT! Kazanan: " + winner;
        if (!g.gameOverShown && g.hwnd) {
            g.gameOverShown = true;
            std::wstring msg = L"Şah Mat! Kazanan: " + winner + L"\n\nBeyaz Doğruluk: %" +
                               std::to_wstring((int)computeAccuracy(chess::WHITE)) +
                               L"\nSiyah Doğruluk: %" + std::to_wstring((int)computeAccuracy(chess::BLACK));
            MessageBoxW(g.hwnd, msg.c_str(), L"Oyun Bitti", MB_OK | MB_ICONINFORMATION);
        }
    } else {
        g.statusText = L"PAT! Oyun berabere bitti.";
        if (!g.gameOverShown && g.hwnd) {
            g.gameOverShown = true;
            MessageBoxW(g.hwnd, L"Pat — Oyun berabere bitti.", L"Oyun Bitti", MB_OK | MB_ICONINFORMATION);
        }
    }
    g.aiPending = false;
    if (g.hwnd) KillTimer(g.hwnd, ID_TIMER_AI);
    return true;
}

static void triggerAIIfNeeded() {
    if (!g.vsAIMode || !g.hwnd) { g.aiPending = false; return; }
    if (g.board.turn == g.myColor) { g.aiPending = false; return; }
    if (g.board.genLegal().empty()) { g.aiPending = false; return; }
    g.aiPending = true;
    g.statusText = L"Yapay zeka düşünüyor (Elo " + std::to_wstring(g.targetElo) + L")...";
    SetTimer(g.hwnd, ID_TIMER_AI, 460, nullptr);
}

static void commitMove(const chess::Move& m, bool fromScreen = false) {
    commitMoveBatch({m}, fromScreen);
    if (!checkGameOver() && !fromScreen) {
        triggerAIIfNeeded();
    }
}

static void undoLastMove() {
    if (g.history.empty()) return;
    int steps = (g.vsAIMode && g.board.turn == g.myColor && g.history.size() >= 2) ? 2 : 1;
    for (int k = 0; k < steps && !g.history.empty(); ++k) {
        auto back = g.history.back();
        g.history.pop_back();
        g.historyUCI.pop_back();
        g.board.unmakeMove(back.move, back.undo);
    }
    if (!g.history.empty()) {
        g.lastFrom = g.history.back().move.from;
        g.lastTo = g.history.back().move.to;
        g.lastBadge = g.history.back().badge;
    } else {
        g.lastFrom = g.lastTo = -1;
        g.lastBadge = badges::MB_NONE;
    }
    recountBadges();
    refreshHistoryList();
    g.selectedSq = -1;
    g.legalForSelected.clear();
    g.pendingSeq.clear();
    g.pendingCount = 0;
    g.aiPending = false;
    g.gameOverShown = false;
    if (g.hwnd) KillTimer(g.hwnd, ID_TIMER_AI);
    g.statusText = (steps == 2) ? L"Senin ve AI hamlesi geri alındı." : L"Son hamle geri alındı.";
    startEngineSearch();
    InvalidateRect(g.hwnd, nullptr, FALSE);
}

static void resetGame() {
    g.board.reset();
    g.history.clear();
    g.historyUCI.clear();
    g.mistakes.clear();
    g.trainerActive = false;
    g.hasSavedBoard = false;
    g.hintStage = 0;
    g.showThreat = false;
    if (g.btnTrainer) SetWindowTextW(g.btnTrainer, L"Hata Antrenmanı");
    applyClockPreset(g.clockPreset, true);
    recountBadges();
    refreshHistoryList();
    g.lastFrom = g.lastTo = -1;
    g.lastBadge = badges::MB_NONE;
    g.selectedSq = -1;
    g.legalForSelected.clear();
    g.pendingSeq.clear();
    g.pendingCount = 0;
    g.lastMismatch = -1;
    g.aiPending = false;
    g.gameOverShown = false;
    if (g.hwnd) KillTimer(g.hwnd, ID_TIMER_AI);
    g.statusText = L"Tahta sıfırlandı.";
    startEngineSearch();
    triggerAIIfNeeded();
    InvalidateRect(g.hwnd, nullptr, FALSE);
}

static PointF sqCenter(int sq) {
    int r = chess::sqRow(sq);
    int c = chess::sqCol(sq);
    int vr = g.flipped ? (7 - r) : r;
    int vc = g.flipped ? (7 - c) : c;
    return PointF(float(g.lm.boardX + vc * g.lm.sqSize + g.lm.sqSize * 0.5f),
                  float(g.lm.boardY + vr * g.lm.sqSize + g.lm.sqSize * 0.5f));
}

static int hitTestSquare(int mx, int my) {
    if (mx < g.lm.boardX || mx >= g.lm.boardX + g.lm.boardSize ||
        my < g.lm.boardY || my >= g.lm.boardY + g.lm.boardSize)
        return -1;
    int vc = (mx - g.lm.boardX) / g.lm.sqSize;
    int vr = (my - g.lm.boardY) / g.lm.sqSize;
    int r = g.flipped ? (7 - vr) : vr;
    int c = g.flipped ? (7 - vc) : vc;
    return chess::sqIndex(r, c);
}

static void drawRoundedRect(Graphics& gfx, float x, float y, float w, float h, float r, Color fill, Color border, float borderW = 1.0f) {
    GraphicsPath path;
    float d = r * 2.0f;
    path.AddArc(x, y, d, d, 180, 90);
    path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    path.AddArc(x, y + h - d, d, d, 90, 90);
    path.CloseFigure();
    SolidBrush br(fill);
    gfx.FillPath(&br, &path);
    if (borderW > 0.0f && border.GetA() > 0) {
        Pen pen(border, borderW);
        gfx.DrawPath(&pen, &path);
    }
}

static void drawArrow(Graphics& gfx, int fromSq, int toSq, Color color, float thickness) {
    if (fromSq < 0 || toSq < 0 || fromSq == toSq) return;
    PointF p1 = sqCenter(fromSq);
    PointF p2 = sqCenter(toSq);
    float dx = p2.X - p1.X, dy = p2.Y - p1.Y;
    float len = std::sqrt(dx * dx + dy * dy);
    if (len < 1.0f) return;
    float ux = dx / len, uy = dy / len;
    float px = -uy, py = ux;

    float startOff = g.lm.sqSize * 0.14f;
    float headLen = g.lm.sqSize * 0.30f;
    float headW = g.lm.sqSize * 0.19f;

    PointF s(p1.X + ux * startOff, p1.Y + uy * startOff);
    PointF shaftEnd(p2.X - ux * (headLen * 0.72f), p2.Y - uy * (headLen * 0.72f));

    Pen shaftPen(color, thickness);
    shaftPen.SetStartCap(LineCapRound);
    shaftPen.SetEndCap(LineCapFlat);
    gfx.DrawLine(&shaftPen, s, shaftEnd);

    PointF head[3] = {
        p2,
        PointF(p2.X - ux * headLen + px * headW, p2.Y - uy * headLen + py * headW),
        PointF(p2.X - ux * headLen - px * headW, p2.Y - uy * headLen - py * headW)
    };
    SolidBrush headBrush(color);
    gfx.FillPolygon(&headBrush, head, 3);
}

// Crisp vector icons for sidebar rail, tabs, and brand emblem
static void drawUiIcon(Graphics& gfx, int iconId, float cx, float cy, float sz, Color clr) {
    Pen p(clr, std::max(1.5f, sz * 0.11f));
    p.SetStartCap(LineCapRound);
    p.SetEndCap(LineCapRound);
    p.SetLineJoin(LineJoinRound);
    SolidBrush br(clr);
    float r = sz * 0.5f;

    if (iconId == 0) {
        // Analiz: Magnifying glass
        float gr = r * 0.54f;
        gfx.DrawEllipse(&p, cx - gr - r * 0.12f, cy - gr - r * 0.12f, gr * 2, gr * 2);
        gfx.DrawLine(&p, cx + gr * 0.42f, cy + gr * 0.42f, cx + r * 0.72f, cy + r * 0.72f);
    } else if (iconId == 1) {
        // Açılışlar: Open book
        PointF leftP[4] = {
            PointF(cx, cy - r * 0.42f), PointF(cx - r * 0.72f, cy - r * 0.56f),
            PointF(cx - r * 0.72f, cy + r * 0.48f), PointF(cx, cy + r * 0.62f)
        };
        PointF rightP[4] = {
            PointF(cx, cy - r * 0.42f), PointF(cx + r * 0.72f, cy - r * 0.56f),
            PointF(cx + r * 0.72f, cy + r * 0.48f), PointF(cx, cy + r * 0.62f)
        };
        gfx.DrawPolygon(&p, leftP, 4);
        gfx.DrawPolygon(&p, rightP, 4);
    } else if (iconId == 2) {
        // Rapor: Bar chart
        float bw = r * 0.34f;
        gfx.FillRectangle(&br, cx - r * 0.72f, cy + r * 0.06f, bw, r * 0.58f);
        gfx.FillRectangle(&br, cx - bw * 0.5f,  cy - r * 0.52f, bw, r * 1.16f);
        gfx.FillRectangle(&br, cx + r * 0.38f, cy - r * 0.18f, bw, r * 0.82f);
    } else if (iconId == 3) {
        // Ayarlar: Sliders / gear
        gfx.DrawEllipse(&p, cx - r * 0.36f, cy - r * 0.36f, r * 0.72f, r * 0.72f);
        for (int k = 0; k < 8; ++k) {
            float ang = k * 0.785398f;
            gfx.DrawLine(&p, cx + std::cos(ang) * r * 0.48f, cy + std::sin(ang) * r * 0.48f,
                             cx + std::cos(ang) * r * 0.72f, cy + std::sin(ang) * r * 0.72f);
        }
    } else if (iconId == 4) {
        // Patch Notes: Document icon
        gfx.DrawRectangle(&p, cx - r * 0.52f, cy - r * 0.64f, r * 1.04f, r * 1.28f);
        gfx.DrawLine(&p, cx - r * 0.28f, cy - r * 0.26f, cx + r * 0.28f, cy - r * 0.26f);
        gfx.DrawLine(&p, cx - r * 0.28f, cy + r * 0.02f, cx + r * 0.28f, cy + r * 0.02f);
        gfx.DrawLine(&p, cx - r * 0.28f, cy + r * 0.30f, cx + r * 0.12f, cy + r * 0.30f);
    } else if (iconId == 5) {
        // Brand emblem: Chess crown
        PointF cr[7] = {
            PointF(cx - r * 0.64f, cy + r * 0.48f), PointF(cx - r * 0.72f, cy - r * 0.22f),
            PointF(cx - r * 0.28f, cy + r * 0.08f), PointF(cx, cy - r * 0.52f),
            PointF(cx + r * 0.28f, cy + r * 0.08f), PointF(cx + r * 0.72f, cy - r * 0.22f),
            PointF(cx + r * 0.64f, cy + r * 0.48f)
        };
        gfx.FillPolygon(&br, cr, 7);
    }
}

static void drawVectorPiece(Graphics& gfx, int piece, float x, float y, float sz) {
    if (piece == chess::EMPTY) return;
    bool isW = chess::isWhite(piece);
    int pt = chess::pieceType(piece);

    Color topClr = isW ? Color(255, 255, 255, 255) : Color(255, 84, 90, 100);
    Color botClr = isW ? Color(255, 224, 228, 232) : Color(255, 36, 40, 46);
    Color stroke = isW ? Color(255, 36, 42, 50) : Color(255, 16, 19, 24);
    Color accent = isW ? Color(255, 200, 206, 214) : Color(255, 128, 136, 148);

    LinearGradientBrush bFill(PointF(x, y + sz * 0.12f), PointF(x, y + sz * 0.88f), topClr, botClr);
    Pen pen(stroke, std::max(1.5f, sz * 0.036f));
    pen.SetLineJoin(LineJoinRound);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);

    auto P = [&](float nx, float ny) -> PointF { return PointF(x + nx * sz, y + ny * sz); };

    SolidBrush shadow(Color(68, 0, 0, 0));
    gfx.FillEllipse(&shadow, x + sz * 0.20f, y + sz * 0.79f, sz * 0.60f, sz * 0.14f);

    if (pt == 1) {
        gfx.FillEllipse(&bFill, x + sz * 0.36f, y + sz * 0.19f, sz * 0.28f, sz * 0.26f);
        gfx.DrawEllipse(&pen,   x + sz * 0.36f, y + sz * 0.19f, sz * 0.28f, sz * 0.26f);
        PointF body[] = { P(0.41f, 0.44f), P(0.59f, 0.44f), P(0.67f, 0.72f), P(0.33f, 0.72f) };
        gfx.FillPolygon(&bFill, body, 4);
        gfx.DrawPolygon(&pen,   body, 4);
        PointF base[] = { P(0.24f, 0.86f), P(0.27f, 0.72f), P(0.73f, 0.72f), P(0.76f, 0.86f) };
        gfx.FillPolygon(&bFill, base, 4);
        gfx.DrawPolygon(&pen,   base, 4);
        gfx.DrawLine(&pen, P(0.36f, 0.47f), P(0.64f, 0.47f));
    } else if (pt == 4) {
        PointF tower[] = {
            P(0.25f, 0.18f), P(0.35f, 0.18f), P(0.35f, 0.28f),
            P(0.44f, 0.28f), P(0.44f, 0.18f), P(0.56f, 0.18f),
            P(0.56f, 0.28f), P(0.65f, 0.28f), P(0.65f, 0.18f),
            P(0.75f, 0.18f), P(0.75f, 0.34f), P(0.66f, 0.40f),
            P(0.69f, 0.72f), P(0.78f, 0.77f), P(0.78f, 0.86f),
            P(0.22f, 0.86f), P(0.22f, 0.77f), P(0.31f, 0.72f),
            P(0.34f, 0.40f), P(0.25f, 0.34f)
        };
        gfx.FillPolygon(&bFill, tower, 20);
        gfx.DrawPolygon(&pen,   tower, 20);
        gfx.DrawLine(&pen, P(0.34f, 0.40f), P(0.66f, 0.40f));
        gfx.DrawLine(&pen, P(0.31f, 0.72f), P(0.69f, 0.72f));
    } else if (pt == 2) {
        PointF kn[] = {
            P(0.24f, 0.86f), P(0.24f, 0.75f), P(0.33f, 0.67f),
            P(0.39f, 0.50f), P(0.28f, 0.52f), P(0.21f, 0.46f),
            P(0.23f, 0.36f), P(0.36f, 0.24f), P(0.40f, 0.14f),
            P(0.50f, 0.20f), P(0.62f, 0.20f), P(0.74f, 0.32f),
            P(0.76f, 0.54f), P(0.70f, 0.72f), P(0.77f, 0.76f),
            P(0.77f, 0.86f)
        };
        gfx.FillPolygon(&bFill, kn, 16);
        gfx.DrawPolygon(&pen,   kn, 16);
        SolidBrush eye(isW ? Color(255, 35, 38, 42) : Color(255, 220, 225, 232));
        gfx.FillEllipse(&eye, x + sz * 0.40f, y + sz * 0.30f, sz * 0.06f, sz * 0.06f);
        gfx.DrawLine(&pen, P(0.27f, 0.43f), P(0.31f, 0.43f));
        gfx.DrawLine(&pen, P(0.26f, 0.75f), P(0.75f, 0.75f));
    } else if (pt == 3) {
        gfx.FillEllipse(&bFill, x + sz * 0.45f, y + sz * 0.12f, sz * 0.10f, sz * 0.10f);
        gfx.DrawEllipse(&pen,   x + sz * 0.45f, y + sz * 0.12f, sz * 0.10f, sz * 0.10f);
        PointF mitre[] = {
            P(0.50f, 0.21f), P(0.66f, 0.38f), P(0.62f, 0.62f),
            P(0.38f, 0.62f), P(0.34f, 0.38f)
        };
        gfx.FillPolygon(&bFill, mitre, 5);
        gfx.DrawPolygon(&pen,   mitre, 5);
        Pen slashPen(isW ? stroke : accent, std::max(1.8f, sz * 0.036f));
        gfx.DrawLine(&slashPen, P(0.46f, 0.32f), P(0.58f, 0.46f));
        PointF base[] = {
            P(0.31f, 0.66f), P(0.69f, 0.66f), P(0.77f, 0.80f),
            P(0.77f, 0.86f), P(0.23f, 0.86f), P(0.23f, 0.80f)
        };
        gfx.FillPolygon(&bFill, base, 6);
        gfx.DrawPolygon(&pen,   base, 6);
        gfx.DrawLine(&pen, P(0.30f, 0.77f), P(0.70f, 0.77f));
    } else if (pt == 5) {
        PointF crown[] = {
            P(0.28f, 0.74f), P(0.18f, 0.34f), P(0.35f, 0.50f),
            P(0.37f, 0.25f), P(0.50f, 0.46f), P(0.63f, 0.25f),
            P(0.65f, 0.50f), P(0.82f, 0.34f), P(0.72f, 0.74f)
        };
        gfx.FillPolygon(&bFill, crown, 9);
        gfx.DrawPolygon(&pen,   crown, 9);
        float jr = sz * 0.055f;
        float jx[5] = {0.18f, 0.37f, 0.50f, 0.63f, 0.82f};
        float jy[5] = {0.31f, 0.22f, 0.18f, 0.22f, 0.31f};
        gfx.DrawLine(&pen, P(0.50f, 0.44f), P(0.50f, 0.22f));
        for (int i = 0; i < 5; ++i) {
            gfx.FillEllipse(&bFill, x + jx[i] * sz - jr, y + jy[i] * sz - jr, jr * 2, jr * 2);
            gfx.DrawEllipse(&pen,   x + jx[i] * sz - jr, y + jy[i] * sz - jr, jr * 2, jr * 2);
        }
        PointF base[] = { P(0.24f, 0.86f), P(0.27f, 0.72f), P(0.73f, 0.72f), P(0.76f, 0.86f) };
        gfx.FillPolygon(&bFill, base, 4);
        gfx.DrawPolygon(&pen,   base, 4);
        gfx.DrawLine(&pen, P(0.28f, 0.78f), P(0.72f, 0.78f));
    } else if (pt == 6) {
        Pen crossPen(stroke, std::max(2.2f, sz * 0.055f));
        gfx.DrawLine(&crossPen, P(0.50f, 0.11f), P(0.50f, 0.29f));
        gfx.DrawLine(&crossPen, P(0.41f, 0.19f), P(0.59f, 0.19f));
        PointF body[] = {
            P(0.30f, 0.72f), P(0.20f, 0.48f), P(0.26f, 0.33f),
            P(0.40f, 0.30f), P(0.50f, 0.39f), P(0.60f, 0.30f),
            P(0.74f, 0.33f), P(0.80f, 0.48f), P(0.70f, 0.72f)
        };
        gfx.FillPolygon(&bFill, body, 9);
        gfx.DrawPolygon(&pen,   body, 9);
        gfx.DrawLine(&pen, P(0.50f, 0.39f), P(0.50f, 0.68f));
        PointF base[] = { P(0.24f, 0.86f), P(0.27f, 0.72f), P(0.73f, 0.72f), P(0.76f, 0.86f) };
        gfx.FillPolygon(&bFill, base, 4);
        gfx.DrawPolygon(&pen,   base, 4);
        gfx.DrawLine(&pen, P(0.28f, 0.78f), P(0.72f, 0.78f));
    }
}

static void drawMainScene(HDC hdc, int cw, int ch) {
    static HDC s_memDC = nullptr;
    static HBITMAP s_memBmp = nullptr;
    static HGDIOBJ s_oldBmp = nullptr;
    static int s_w = 0, s_h = 0;
    if (!s_memDC || cw != s_w || ch != s_h) {
        if (s_memDC) {
            SelectObject(s_memDC, s_oldBmp);
            DeleteObject(s_memBmp);
            DeleteDC(s_memDC);
        }
        s_memDC = CreateCompatibleDC(hdc);
        s_memBmp = CreateCompatibleBitmap(hdc, cw, ch);
        s_oldBmp = SelectObject(s_memDC, s_memBmp);
        s_w = cw; s_h = ch;
    }
    HDC memDC = s_memDC;

    RECT full{0, 0, cw, ch};
    FillRect(memDC, &full, g.brushBg);

    Graphics gfx(memDC);
    gfx.SetSmoothingMode(SmoothingModeAntiAlias);
    gfx.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    SetBkMode(memDC, TRANSPARENT);
    HGDIOBJ oldF = SelectObject(memDC, g.fontSmall);

    // Snapshot engine state
    uci::AnalysisResult anCopy;
    chess::Engine::RankedMove pickCopy{}, trapCopy{};
    bool hasPick = false, hasTrap = false;
    int whiteCP = 0, depth = 0, mateIn = 0;
    bool isMate = false;
    {
        std::lock_guard<std::mutex> lk(g.resMtx);
        anCopy = g.latestAnalysis;
        pickCopy = g.eloPick; hasPick = g.hasEloPick;
        trapCopy = g.trapWarn; hasTrap = g.hasTrapWarn;
        whiteCP = g.latestWhiteCP; depth = g.latestDepth;
        isMate = g.latestIsMate; mateIn = g.latestMateIn;
    }

    int bx = g.lm.boardX, by = g.lm.boardY, bs = g.lm.boardSize, sqs = g.lm.sqSize;
    int px = g.lm.panelX, pw = g.lm.panelW;

    // 1) Slim Left Icon Sidebar with crisp vector icons + hover highlights
    drawRoundedRect(gfx, 0, 0, (float)g.lm.railW, (float)ch, 0.0f, Color(255, 16, 19, 23), Color(0, 0, 0, 0), 0.0f);
    Pen divPen(Color(255, 38, 44, 53), 1.0f);
    gfx.DrawLine(&divPen, g.lm.railW, 0, g.lm.railW, ch);

    // Single unified left rail menu button (replaces 4 separate icons)
    {
        int ry = 46;
        bool hovered = (g.hoverRail == 0);
        drawRoundedRect(gfx, 6.0f, (float)ry, 32.0f, 32.0f, 8.0f,
                        hovered ? Color(255, 40, 58, 84) : Color(255, 30, 44, 64),
                        Color(255, 59, 130, 246), 1.2f);
        SolidBrush barBr(Color(255, 59, 130, 246));
        gfx.FillRectangle(&barBr, 0, ry + 6, 3, 20);
        Color iconClr = hovered ? Color(255, 165, 210, 255) : Color(255, 110, 175, 255);
        drawUiIcon(gfx, g.activeTab, 22.0f, float(ry + 16), 18.0f, iconClr);
    }

    // Bottom rail shortcut icon: Patch Notes
    int pnRy = ch - 42;
    if (g.hoverRail == 4) {
        drawRoundedRect(gfx, 6.0f, (float)pnRy, 32.0f, 32.0f, 7.0f, Color(255, 28, 34, 44), Color(255, 58, 68, 82), 1.0f);
    }
    drawUiIcon(gfx, 4, 22.0f, float(pnRy + 16), 17.0f, g.hoverRail == 4 ? Color(255, 230, 240, 255) : Color(255, 134, 146, 162));

    // 2) Thin Top Header Bar
    drawRoundedRect(gfx, (float)g.lm.railW, 0, (float)(cw - g.lm.railW), (float)g.lm.topH, 0.0f,
                    Color(255, 21, 24, 28), Color(0, 0, 0, 0), 0.0f);
    gfx.DrawLine(&divPen, g.lm.railW, g.lm.topH, cw, g.lm.topH);

    // Brand emblem (Chess Crown vector logo!) + title
    drawRoundedRect(gfx, (float)(g.lm.railW + 10), 6.0f, 22.0f, 22.0f, 6.0f, Color(255, 47, 129, 247), Color(255, 85, 155, 255), 0.8f);
    drawUiIcon(gfx, 5, float(g.lm.railW + 21), 17.0f, 15.0f, Color(255, 255, 255, 255));

    SelectObject(memDC, g.fontBold);
    SetTextColor(memDC, CLR_TEXT);
    RECT tiRc{g.lm.railW + 38, 6, g.lm.railW + 150, 28};
    DrawTextW(memDC, L"Wolim Coach", -1, &tiRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    // Engine status pill
    bool isSF = (g.targetElo > 1800) && (anCopy.fromStockfish || g.useStockfish);
    Color engBg = isSF ? Color(255, 24, 52, 36) : Color(255, 24, 48, 56);
    Color engBr = isSF ? Color(255, 63, 185, 80) : Color(255, 64, 196, 176);
    drawRoundedRect(gfx, (float)(g.lm.railW + 132), 7.0f, 122.0f, 20.0f, 10.0f, engBg, engBr, 1.0f);
    SelectObject(memDC, g.fontSmall);
    SetTextColor(memDC, isSF ? RGB(115, 232, 130) : RGB(110, 232, 212));
    RECT epRc{g.lm.railW + 132, 7, g.lm.railW + 254, 27};
    DrawTextW(memDC, isSF ? L"● Stockfish UCI" : L"● Wolimz Human", -1, &epRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // Elo pill
    drawRoundedRect(gfx, (float)(g.lm.railW + 258), 7.0f, 78.0f, 20.0f, 10.0f, Color(255, 32, 38, 48), Color(255, 58, 68, 82), 1.0f);
    SetTextColor(memDC, CLR_TEXT);
    RECT eloPill{g.lm.railW + 258, 7, g.lm.railW + 336, 27};
    std::wstring epTxt = L"Elo " + std::to_wstring(g.targetElo);
    DrawTextW(memDC, epTxt.c_str(), -1, &eloPill, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // AI mode active pill
    int nextPillX = g.lm.railW + 344;
    if (g.vsAIMode) {
        drawRoundedRect(gfx, (float)nextPillX, 7.0f, 74.0f, 20.0f, 10.0f, Color(255, 54, 34, 72), Color(255, 163, 113, 247), 1.0f);
        SetTextColor(memDC, RGB(210, 175, 255));
        RECT aiRc{nextPillX, 7, nextPillX + 74, 27};
        DrawTextW(memDC, L"● AI Modu", -1, &aiRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        nextPillX += 82;
    }

    // Streamproof pill
    if (g.streamproof) {
        drawRoundedRect(gfx, (float)nextPillX, 7.0f, 70.0f, 20.0f, 10.0f, Color(255, 26, 40, 62), Color(255, 47, 129, 247), 1.0f);
        SetTextColor(memDC, RGB(120, 180, 255));
        RECT spRc{nextPillX, 7, nextPillX + 70, 27};
        DrawTextW(memDC, L"Gizli Mod", -1, &spRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    // "by Wolimz" subtle in top bar left of Patch Notes
    SetTextColor(memDC, RGB(130, 142, 158));
    RECT sigRc{cw - 242, 6, cw - 158, 28};
    DrawTextW(memDC, L"by Wolimz", -1, &sigRc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    // 3) Material points strip above & below board
    int wPts = 0, bPts = 0;
    chess::Engine::materialPoints(g.board, wPts, bPts);
    int topPts = g.flipped ? wPts : bPts;
    int botPts = g.flipped ? bPts : wPts;
    int topDiff = topPts - botPts;
    int botDiff = botPts - topPts;
    std::wstring evalStr = formatScore(isMate, mateIn, whiteCP);

    SelectObject(memDC, g.fontSmall);
    SetTextColor(memDC, CLR_MUTED);
    if (g.clockPreset > 0) {
        int topSec = g.flipped ? g.whiteTimeSec : g.blackTimeSec;
        bool topTurn = (g.board.turn == (g.flipped ? chess::WHITE : chess::BLACK));
        Color cBg = (topSec <= 15) ? Color(255, 86, 26, 28) : (topTurn ? Color(255, 36, 48, 68) : Color(255, 24, 30, 40));
        Color cBr = (topSec <= 15) ? Color(255, 239, 68, 68) : (topTurn ? Color(255, 59, 130, 246) : Color(255, 43, 54, 72));
        drawRoundedRect(gfx, float(bx), float(by - 22), 62.0f, 19.0f, 6.0f, cBg, cBr, 1.0f);
        SelectObject(memDC, g.fontBold);
        SetTextColor(memDC, (topSec <= 15) ? RGB(255, 130, 130) : RGB(238, 243, 250));
        RECT tcRc{bx, by - 22, bx + 62, by - 3};
        DrawTextW(memDC, formatClockMMSS(topSec).c_str(), -1, &tcRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    if (g.trainerActive && g.trainerIdx >= 0 && g.trainerIdx < (int)g.mistakes.size()) {
        drawRoundedRect(gfx, float(bx + 70), float(by - 22), 205.0f, 19.0f, 6.0f, Color(255, 20, 56, 52), Color(255, 20, 184, 166), 1.0f);
        SelectObject(memDC, g.fontSmall);
        SetTextColor(memDC, RGB(120, 245, 225));
        RECT trB{bx + 70, by - 22, bx + 275, by - 3};
        std::wstring trTxt = L"Antrenman " + std::to_wstring(g.trainerIdx + 1) + L"/" + std::to_wstring(g.mistakes.size()) + L" — En iyiyi oyna!";
        DrawTextW(memDC, trTxt.c_str(), -1, &trB, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    SelectObject(memDC, g.fontSmall);
    SetTextColor(memDC, CLR_MUTED);
    RECT topInfo{bx, by - 20, bx + bs, by - 2};
    std::wstring tiStr = std::wstring(g.flipped ? L"Beyaz" : L"Siyah") + L" • " + std::to_wstring(topPts) + L"p";
    if (topDiff > 0) tiStr += L" (+" + std::to_wstring(topDiff) + L")";
    DrawTextW(memDC, tiStr.c_str(), -1, &topInfo, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    // Left: slim vertical evaluation bar (En Croissant style!)
    float ex = (float)g.lm.evalX, ey = (float)by, ew = (float)g.lm.evalW, eh = (float)bs;
    drawRoundedRect(gfx, ex, ey, ew, eh, 5.0f, Color(255, 42, 46, 52), Color(255, 60, 68, 80), 1.0f);
    double clampedCP = std::clamp(double(whiteCP), -700.0, 700.0);
    double whiteFrac = 0.5 + 0.5 * std::tanh(clampedCP / 280.0);
    if (isMate) whiteFrac = (mateIn > 0) ? 0.98 : 0.02;
    float wH = float(eh * whiteFrac);
    float wTop = g.flipped ? ey : (ey + eh - wH);
    drawRoundedRect(gfx, ex + 1.0f, wTop, ew - 2.0f, std::max(4.0f, wH), 4.0f, Color(255, 236, 240, 244), Color(0,0,0,0), 0.0f);

    // Numeric score neatly placed inside eval bar
    SelectObject(memDC, g.fontSmall);
    bool scoreDarkText = (whiteFrac > 0.14 && !g.flipped) || (whiteFrac < 0.86 && g.flipped);
    SetTextColor(memDC, whiteCP >= 0 ? (scoreDarkText ? RGB(25, 30, 36) : RGB(240, 245, 250)) : RGB(240, 245, 250));
    RECT evRc{g.lm.evalX - 4, g.flipped ? by + 4 : by + bs - 22, g.lm.evalX + g.lm.evalW + 4, g.flipped ? by + 22 : by + bs - 4};
    DrawTextW(memDC, evalStr.c_str(), -1, &evRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // 4) Modern Slate-Blue & Off-White Chess Board (like image_af8ea8.jpg!)
    SolidBrush lightSq(Color(255, 222, 227, 230)); // #DEE3E6
    SolidBrush darkSq(Color(255, 140, 162, 173));  // #8CA2AD
    SolidBrush lastLight(Color(255, 142, 212, 195));
    SolidBrush lastDark(Color(255, 89, 173, 152));
    SolidBrush selBrush(Color(150, 245, 215, 90));

    FontFamily ff(L"Segoe UI");
    Font coordFont(&ff, std::max(7.5f, float(sqs) * 0.135f), FontStyleBold, UnitPoint);

    for (int vr = 0; vr < 8; ++vr) {
        for (int vc = 0; vc < 8; ++vc) {
            int br = g.flipped ? (7 - vr) : vr;
            int bc = g.flipped ? (7 - vc) : vc;
            int bIdx = chess::sqIndex(br, bc);
            bool isLight = ((vr + vc) % 2 == 0);
            int sx = bx + vc * sqs;
            int sy = by + vr * sqs;

            if (bIdx == g.lastFrom || bIdx == g.lastTo)
                gfx.FillRectangle(isLight ? &lastLight : &lastDark, sx, sy, sqs, sqs);
            else
                gfx.FillRectangle(isLight ? &lightSq : &darkSq, sx, sy, sqs, sqs);

            if (bIdx == g.selectedSq)
                gfx.FillRectangle(&selBrush, sx, sy, sqs, sqs);

            SolidBrush coordBrush(isLight ? Color(255, 108, 130, 142) : Color(255, 226, 232, 236));
            if (vc == 0) {
                wchar_t rch[2] = { wchar_t(L'8' - br), 0 };
                gfx.DrawString(rch, 1, &coordFont, PointF(float(sx + 2), float(sy + 2)), &coordBrush);
            }
            if (vr == 7) {
                wchar_t fch[2] = { wchar_t(L'a' + bc), 0 };
                gfx.DrawString(fch, 1, &coordFont, PointF(float(sx + sqs - 11), float(sy + sqs - 16)), &coordBrush);
            }
        }
    }

    // Glowing red radial check highlight!
    if (g.board.inCheck(g.board.turn)) {
        int kSq = g.board.findKing(g.board.turn);
        if (kSq >= 0) {
            int kr = g.flipped ? (7 - chess::sqRow(kSq)) : chess::sqRow(kSq);
            int kc = g.flipped ? (7 - chess::sqCol(kSq)) : chess::sqCol(kSq);
            float kx = float(bx + kc * sqs), ky = float(by + kr * sqs);
            GraphicsPath gp;
            gp.AddEllipse(kx - sqs * 0.08f, ky - sqs * 0.08f, sqs * 1.16f, sqs * 1.16f);
            PathGradientBrush pgb(&gp);
            pgb.SetCenterColor(Color(225, 240, 48, 48));
            Color surr[1] = { Color(0, 220, 30, 30) };
            int cnt = 1;
            pgb.SetSurroundColors(surr, &cnt);
            gfx.FillRectangle(&pgb, kx, ky, (float)sqs, (float)sqs);
        }
    }

    for (const auto& m : g.legalForSelected) {
        PointF c = sqCenter(m.to);
        if (g.board.sq[m.to] == chess::EMPTY) {
            SolidBrush dot(Color(115, 25, 35, 42));
            float r = sqs * 0.15f;
            gfx.FillEllipse(&dot, c.X - r, c.Y - r, r * 2, r * 2);
        } else {
            Pen ring(Color(145, 25, 35, 42), 4.0f);
            float r = sqs * 0.41f;
            gfx.DrawEllipse(&ring, c.X - r, c.Y - r, r * 2, r * 2);
        }
    }

    for (int i = 0; i < 64; ++i) {
        int p = g.board.sq[i];
        if (p == chess::EMPTY) continue;
        int br = chess::sqRow(i), bc = chess::sqCol(i);
        int vr = g.flipped ? (7 - br) : br;
        int vc = g.flipped ? (7 - bc) : bc;
        drawVectorPiece(gfx, p, float(bx + vc * sqs), float(by + vr * sqs), float(sqs));
    }

    // Arrows: Opening-ONLY yellow arrow while on selected opening/defense line;
    // then engine tactic arrow (blue/green) + thin red trap warning.
    bool isMyTurn = (g.board.turn == g.myColor);
    chess::Move opMove;
    bool hasOpMove = false;
    if (g.selectedOpening >= 0 && g.selectedOpening < (int)g.openings.size()) {
        std::string nextUCI = chess::getOpeningNextMove(g.openings[g.selectedOpening], g.historyUCI);
        if (!nextUCI.empty()) {
            opMove = g.board.parseUCI(nextUCI);
            if (!opMove.isNull()) hasOpMove = true;
        }
    }
    bool openingActive = (hasOpMove && g.board.turn == g.myColor);
    if (openingActive) {
        drawArrow(gfx, opMove.from, opMove.to, Color(235, 240, 190, 50), sqs * 0.14f);
    } else {
        chess::Move pvArrowMove = pickCopy.move;
        if (g.selectedPV > 0 && g.selectedPV < (int)anCopy.lines.size()) {
            pvArrowMove = anCopy.lines[g.selectedPV].firstMove;
        }
        if (!pvArrowMove.isNull()) {
            Color aClr = isMyTurn ? Color(215, 47, 129, 247) : Color(175, 110, 165, 225);
            drawArrow(gfx, pvArrowMove.from, pvArrowMove.to, aClr, sqs * 0.14f);
        }
        if (hasTrap && isMyTurn && g.selectedPV == 0 && !trapCopy.move.isNull()) {
            drawArrow(gfx, trapCopy.move.from, trapCopy.move.to, Color(140, 248, 81, 73), sqs * 0.08f);
        }
    }

    if (g.hintStage >= 1 && !g.hintMove.isNull()) {
        int hr = g.flipped ? (7 - chess::sqRow(g.hintMove.from)) : chess::sqRow(g.hintMove.from);
        int hc = g.flipped ? (7 - chess::sqCol(g.hintMove.from)) : chess::sqCol(g.hintMove.from);
        Pen hPen(Color(240, 245, 180, 35), 3.5f);
        gfx.DrawEllipse(&hPen, float(bx + hc * sqs + 3), float(by + hr * sqs + 3), float(sqs - 6), float(sqs - 6));
        if (g.hintStage >= 2) drawArrow(gfx, g.hintMove.from, g.hintMove.to, Color(235, 245, 175, 25), sqs * 0.16f);
    }
    if (g.showThreat && !g.threatMove.isNull()) {
        drawArrow(gfx, g.threatMove.from, g.threatMove.to, Color(230, 239, 68, 68), sqs * 0.14f);
    }

    // Move-quality badge on top-right corner of destination square
    if (g.lastTo >= 0 && g.lastBadge != badges::MB_NONE) {
        int br = chess::sqRow(g.lastTo), bc = chess::sqCol(g.lastTo);
        int vr = g.flipped ? (7 - br) : br;
        int vc = g.flipped ? (7 - bc) : bc;
        float badgeR = std::max(10.0f, float(sqs) * 0.20f);
        float cx = float(bx + (vc + 1) * sqs) - badgeR * 0.50f;
        float cy = float(by + vr * sqs) + badgeR * 0.50f;
        badges::drawMoveBadge(gfx, g.lastBadge, cx, cy, badgeR);
    }

    Pen bBorder(Color(255, 58, 66, 78), 1.5f);
    gfx.DrawRectangle(&bBorder, bx - 1, by - 1, bs + 2, bs + 2);

    // Bottom info strip under board
    SelectObject(memDC, g.fontSmall);
    SetTextColor(memDC, CLR_MUTED);
    int biOff = 0;
    if (g.clockPreset > 0) {
        int botSec = g.flipped ? g.blackTimeSec : g.whiteTimeSec;
        bool botTurn = (g.board.turn == (g.flipped ? chess::BLACK : chess::WHITE));
        Color cBg = (botSec <= 15) ? Color(255, 86, 26, 28) : (botTurn ? Color(255, 36, 48, 68) : Color(255, 24, 30, 40));
        Color cBr = (botSec <= 15) ? Color(255, 239, 68, 68) : (botTurn ? Color(255, 59, 130, 246) : Color(255, 43, 54, 72));
        drawRoundedRect(gfx, float(bx), float(by + bs + 3), 62.0f, 19.0f, 6.0f, cBg, cBr, 1.0f);
        SelectObject(memDC, g.fontBold);
        SetTextColor(memDC, (botSec <= 15) ? RGB(255, 130, 130) : RGB(238, 243, 250));
        RECT bcRc{bx, by + bs + 3, bx + 62, by + bs + 22};
        DrawTextW(memDC, formatClockMMSS(botSec).c_str(), -1, &bcRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        biOff = 68;
    }
    SelectObject(memDC, g.fontSmall);
    SetTextColor(memDC, CLR_MUTED);
    std::wstring botInfo = std::wstring(g.flipped ? L"Siyah" : L"Beyaz") + L" • " + std::to_wstring(botPts) + L"p";
    if (botDiff > 0) botInfo += L" (+" + std::to_wstring(botDiff) + L")";
    RECT biRc{bx + biOff, by + bs + 4, bx + biOff + 102, by + bs + 22};
    DrawTextW(memDC, botInfo.c_str(), -1, &biRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    SetTextColor(memDC, g.tracking ? RGB(115, 224, 130) : CLR_MUTED);
    RECT stRc{bx + 115, by + bs + 4, bx + bs, by + bs + 22};
    std::wstring stLine = g.statusText;
    if (g.regionSet && g.lastMismatch >= 0) stLine += L" • Sapma:" + std::to_wstring(g.lastMismatch);
    DrawTextW(memDC, stLine.c_str(), -1, &stRc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    std::wostringstream accOss;
    accOss << std::fixed << std::setprecision(0)
           << L"Doğruluk: Beyaz %" << computeAccuracy(chess::WHITE)
           << L"  •  Siyah %" << computeAccuracy(chess::BLACK)
           << L"  •  Sarı: Açılış/İpucu  •  Mavi: Motor  •  Kırmızı: Tehdit/Düşme";
    SetTextColor(memDC, RGB(120, 132, 148));
    RECT lgRc{bx, by + bs + 22, bx + bs, by + bs + 40};
    DrawTextW(memDC, accOss.str().c_str(), -1, &lgRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    // 5) Right Panel Tab Bar with crisp vector icons + hover states
    const wchar_t* tabs[4] = { L"Analiz", L"Açılışlar", L"Rapor", L"Ayarlar" };
    int tw = pw / 4;
    for (int i = 0; i < 4; ++i) {
        int tx = px + i * tw;
        bool act = (g.activeTab == i);
        bool hov = (g.hoverTab == i);
        drawRoundedRect(gfx, (float)tx, (float)g.lm.tabY, (float)(tw - 3), (float)g.lm.tabH, 6.0f,
                        act ? Color(255, 36, 48, 66) : (hov ? Color(255, 30, 36, 44) : Color(255, 24, 28, 34)),
                        act ? Color(255, 47, 129, 247) : (hov ? Color(255, 62, 72, 86) : Color(255, 42, 48, 58)), 1.0f);
        Color icClr = act ? Color(255, 110, 175, 255) : (hov ? Color(255, 220, 230, 242) : Color(255, 140, 152, 168));
        drawUiIcon(gfx, i, float(tx + 15), float(g.lm.tabY + g.lm.tabH / 2), 13.0f, icClr);
        SelectObject(memDC, act ? g.fontBold : g.fontSmall);
        SetTextColor(memDC, act ? RGB(235, 245, 255) : (hov ? RGB(220, 230, 242) : CLR_MUTED));
        RECT tr{tx + 24, g.lm.tabY, tx + tw - 5, g.lm.tabY + g.lm.tabH};
        DrawTextW(memDC, tabs[i], -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    // 6) Upper Right Tab Card
    drawRoundedRect(gfx, (float)px, (float)g.lm.cardY, (float)pw, (float)g.lm.cardH, 8.0f,
                    Color(255, 29, 33, 39), Color(255, 50, 57, 68), 1.0f);

    if (g.activeTab == 0) {
        // --- ANALIZ TAB (Modern Stockfish Card + 3 MultiPV lines) ---
        int cy = g.lm.cardY + 10;
        drawRoundedRect(gfx, (float)(px + 10), (float)cy, (float)(pw - 20), 48.0f, 7.0f,
                        Color(255, 36, 41, 49), Color(255, 55, 64, 78), 1.0f);
        // Blue SF icon box with chess crown emblem
        drawRoundedRect(gfx, (float)(px + 18), (float)(cy + 8), 32.0f, 32.0f, 6.0f,
                        isSF ? Color(255, 47, 129, 247) : Color(255, 38, 166, 154), Color(0,0,0,0), 0.0f);
        drawUiIcon(gfx, 5, float(px + 34), float(cy + 24), 19.0f, Color(255, 255, 255, 255));

        SetTextColor(memDC, CLR_TEXT);
        RECT sfTitle{px + 58, cy + 7, px + pw - 92, cy + 25};
        DrawTextW(memDC, isSF ? L"Stockfish UCI (1801–3200)" : L"Wolimz Engine • Human", -1, &sfTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        SelectObject(memDC, g.fontSmall);
        SetTextColor(memDC, CLR_MUTED);
        std::wstring stats = L"Derinlik " + std::to_wstring(depth);
        if (anCopy.nodes > 0) stats += L"  •  " + formatCount(anCopy.nodes) + L" düğüm";
        if (anCopy.nps > 0)   stats += L"  •  " + formatCount(anCopy.nps) + L"/s";
        RECT sfStats{px + 58, cy + 25, px + pw - 92, cy + 43};
        DrawTextW(memDC, stats.c_str(), -1, &sfStats, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        // Score pill right side
        Color scBg = whiteCP >= 0 ? Color(255, 232, 238, 244) : Color(255, 48, 52, 60);
        drawRoundedRect(gfx, (float)(px + pw - 86), (float)(cy + 11), 66.0f, 26.0f, 6.0f, scBg, Color(255, 75, 85, 98), 1.0f);
        SelectObject(memDC, g.fontBold);
        SetTextColor(memDC, whiteCP >= 0 ? RGB(20, 24, 30) : RGB(240, 244, 248));
        RECT scRc{px + pw - 86, cy + 11, px + pw - 20, cy + 37};
        DrawTextW(memDC, evalStr.c_str(), -1, &scRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        // 3 MultiPV lines with hover highlight
        int pvStartY = cy + 56;
        int pvRowH = 38;
        int pvCount = std::min<int>(3, (int)anCopy.lines.size());
        for (int i = 0; i < pvCount; ++i) {
            const auto& pl = anCopy.lines[i];
            int ry = pvStartY + i * (pvRowH + 5);
            bool sel = (g.selectedPV == i);
            bool hov = (g.hoverPV == i);
            drawRoundedRect(gfx, (float)(px + 10), (float)ry, (float)(pw - 20), (float)pvRowH, 6.0f,
                            sel ? Color(255, 34, 48, 66) : (hov ? Color(255, 30, 36, 46) : Color(255, 24, 28, 34)),
                            sel ? Color(255, 47, 129, 247) : (hov ? Color(255, 65, 76, 92) : Color(255, 46, 52, 62)), 1.0f);
            // Line score badge
            std::wstring ps = formatScore(pl.isMate, pl.mateIn, pl.scoreWhiteCP);
            Color pbBg = pl.scoreWhiteCP >= 0 ? Color(255, 232, 238, 244) : Color(255, 52, 58, 66);
            drawRoundedRect(gfx, (float)(px + 16), (float)(ry + 8), 54.0f, 22.0f, 5.0f, pbBg, Color(0,0,0,0), 0.0f);
            SelectObject(memDC, g.fontBold);
            SetTextColor(memDC, pl.scoreWhiteCP >= 0 ? RGB(20, 24, 30) : RGB(240, 245, 250));
            RECT pscRc{px + 16, ry + 8, px + 70, ry + 30};
            DrawTextW(memDC, ps.c_str(), -1, &pscRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

            // SAN variation text
            SelectObject(memDC, g.fontMono);
            SetTextColor(memDC, sel ? RGB(240, 246, 252) : RGB(190, 200, 214));
            RECT pvTxt{px + 78, ry + 2, px + pw - 18, ry + pvRowH - 2};
            DrawTextW(memDC, utf8ToWide(pl.pvSAN).c_str(), -1, &pvTxt, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }

        // Bottom strip: trap warning or opening priority notice
        int warnY = g.lm.cardY + g.lm.cardH - 46;
        drawRoundedRect(gfx, (float)(px + 10), (float)warnY, (float)(pw - 20), 36.0f, 6.0f,
                        Color(255, 24, 28, 34), Color(255, 46, 52, 62), 1.0f);
        SelectObject(memDC, g.fontSmall);
        RECT wRc{px + 18, warnY + 4, px + pw - 18, warnY + 32};
        if (openingActive) {
            SetTextColor(memDC, RGB(248, 200, 72));
            std::wstring txt = L"Açılış aktif — Sıradaki: " + utf8ToWide(chess::Board(g.board).moveToSAN(opMove)) +
                               L" (Sarı ok)";
            DrawTextW(memDC, txt.c_str(), -1, &wRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        } else if (hasTrap && !trapCopy.move.isNull()) {
            int dropCP = (hasPick ? pickCopy.scoreCP : 0) - trapCopy.scoreCP;
            std::wostringstream ts;
            ts << L"⚠ Düşme: " << utf8ToWide(trapCopy.san) << L" oynarsan -" << std::fixed << std::setprecision(1)
               << (std::max(0, dropCP) / 100.0) << L" puan kayıp!";
            SetTextColor(memDC, RGB(248, 145, 95));
            DrawTextW(memDC, ts.str().c_str(), -1, &wRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        } else {
            SetTextColor(memDC, CLR_MUTED);
            DrawTextW(memDC, L"Varyant satırına tıklayarak hamle okunu önizleyebilirsin.", -1, &wRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
    } else if (g.activeTab == 1) {
        // --- AÇILIŞLAR TAB ---
        SelectObject(memDC, g.fontBold);
        SetTextColor(memDC, CLR_TEXT);
        RECT hRc{px + 10, g.lm.cardY + 8, px + pw - 10, g.lm.cardY + 26};
        DrawTextW(memDC, g.myColor == chess::BLACK ? L"EN İYİ 10 SİYAH SAVUNMA" : L"EN İYİ 10 BEYAZ AÇILIŞ", -1, &hRc, DT_LEFT | DT_SINGLELINE);

        int tipY = g.lm.cardY + g.lm.cardH - 68;
        drawRoundedRect(gfx, (float)(px + 10), (float)tipY, (float)(pw - 20), 60.0f, 8.0f,
                        Color(255, 18, 24, 33), Color(255, 43, 54, 72), 1.0f);
        if (g.selectedOpening >= 0 && g.selectedOpening < (int)g.openings.size()) {
            const auto& op = g.openings[g.selectedOpening];
            int wp = 38, dp = 33, bp = 29;
            getOpeningWDL(op.eco, wp, dp, bp);
            SelectObject(memDC, g.fontSmall);
            SetTextColor(memDC, RGB(251, 191, 36));
            std::wstring hdr = (isFavOpening(op.eco) ? L"★ " : L"") + std::wstring(op.eco) + L" • " + op.style;
            RECT oh{px + 16, tipY + 4, px + pw - 16, tipY + 19};
            DrawTextW(memDC, hdr.c_str(), -1, &oh, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
            float wBarX = float(px + 16), wBarW = float(pw - 32), wBarY = float(tipY + 21), wBarH = 7.0f;
            float w1 = wBarW * wp / 100.0f, w2 = wBarW * dp / 100.0f;
            SolidBrush brW(Color(255, 226, 232, 240)), brD(Color(255, 100, 116, 139)), brB(Color(255, 30, 41, 59));
            gfx.FillRectangle(&brW, wBarX, wBarY, w1, wBarH);
            gfx.FillRectangle(&brD, wBarX + w1, wBarY, w2, wBarH);
            gfx.FillRectangle(&brB, wBarX + w1 + w2, wBarY, wBarW - w1 - w2, wBarH);
            SetTextColor(memDC, CLR_MUTED);
            RECT ot{px + 16, tipY + 30, px + pw - 16, tipY + 58};
            std::wstring tipTxt = L"B %" + std::to_wstring(wp) + L" / = %" + std::to_wstring(dp) + L" / S %" + std::to_wstring(bp) + L" — " + op.tip;
            DrawTextW(memDC, tipTxt.c_str(), -1, &ot, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS);
        }
    } else if (g.activeTab == 2) {
        // --- RAPOR TAB (Accuracy bars + 11 Move Badges) ---
        SelectObject(memDC, g.fontBold);
        SetTextColor(memDC, CLR_TEXT);
        RECT hRc{px + 12, g.lm.cardY + 10, px + pw - 12, g.lm.cardY + 28};
        DrawTextW(memDC, L"DOĞRULUK & ROZET ÖZETİ", -1, &hRc, DT_LEFT | DT_SINGLELINE);

        double wAcc = computeAccuracy(chess::WHITE);
        double bAcc = computeAccuracy(chess::BLACK);
        auto drawAccBar = [&](int y, const wchar_t* lbl, double acc, Color fillClr) {
            SelectObject(memDC, g.fontSmall);
            SetTextColor(memDC, CLR_TEXT);
            RECT lr{px + 12, y, px + 80, y + 18};
            DrawTextW(memDC, lbl, -1, &lr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            std::wostringstream ao; ao << std::fixed << std::setprecision(1) << L"%" << acc;
            RECT pr{px + pw - 62, y, px + pw - 12, y + 18};
            DrawTextW(memDC, ao.str().c_str(), -1, &pr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            float bxBar = float(px + 74), bwBar = float(pw - 144);
            drawRoundedRect(gfx, bxBar, float(y + 4), bwBar, 10.0f, 5.0f, Color(255, 42, 48, 56), Color(0,0,0,0), 0.0f);
            drawRoundedRect(gfx, bxBar, float(y + 4), std::max(6.0f, float(bwBar * acc / 100.0)), 10.0f, 5.0f, fillClr, Color(0,0,0,0), 0.0f);
        };
        drawAccBar(g.lm.cardY + 34, L"Beyaz", wAcc, Color(255, 232, 238, 244));
        drawAccBar(g.lm.cardY + 58, L"Siyah", bAcc, Color(255, 92, 178, 120));

        // 11 Chess.com badges grid
        int bgY = g.lm.cardY + 90;
        drawRoundedRect(gfx, (float)(px + 10), (float)bgY, (float)(pw - 20), 54.0f, 6.0f,
                        Color(255, 24, 28, 34), Color(255, 46, 52, 62), 1.0f);
        float cellW = float(pw - 28) / float(badges::MB_COUNT);
        float iconR = std::min(9.0f, cellW * 0.36f);
        for (int i = 0; i < badges::MB_COUNT; ++i) {
            float icx = float(px + 14) + (i + 0.5f) * cellW;
            float icy = float(bgY + 18);
            badges::drawMoveBadge(gfx, (badges::MoveClass)i, icx, icy, iconR);
            RECT cntRc{ int(icx - cellW * 0.5f), bgY + 32, int(icx + cellW * 0.5f), bgY + 48 };
            SelectObject(memDC, g.fontSmall);
            SetTextColor(memDC, g.badgeCounts[i] > 0 ? CLR_TEXT : RGB(95, 104, 118));
            DrawTextW(memDC, std::to_wstring(g.badgeCounts[i]).c_str(), -1, &cntRc, DT_CENTER | DT_SINGLELINE);
        }

        int gX = px + 10, gY = bgY + 62, gW = pw - 20;
        int gH = std::max(44, (g.lm.cardY + g.lm.cardH - 42) - gY);
        drawRoundedRect(gfx, float(gX), float(gY), float(gW), float(gH), 8.0f,
                        Color(255, 16, 21, 29), Color(255, 43, 54, 72), 1.0f);
        float midY = gY + gH * 0.5f;
        Pen zeroPen(Color(110, 148, 163, 184), 1.0f);
        gfx.DrawLine(&zeroPen, float(gX + 4), midY, float(gX + gW - 4), midY);

        if (!g.history.empty()) {
            size_t n = g.history.size();
            float dx = (n > 1) ? float(gW - 16) / float(n - 1) : 0.0f;
            std::vector<PointF> pts;
            pts.reserve(n);
            for (size_t i = 0; i < n; ++i) {
                float pxPt = gX + 8 + ((n > 1) ? i * dx : (gW - 16) * 0.5f);
                float norm = std::clamp(g.history[i].evalAfterWhiteCP / 600.0f, -1.0f, 1.0f);
                float pyPt = midY - norm * (gH * 0.42f);
                pts.push_back(PointF(pxPt, pyPt));
            }
            if (pts.size() >= 2) {
                Pen linePen(Color(255, 59, 130, 246), 2.0f);
                gfx.DrawLines(&linePen, pts.data(), (INT)pts.size());
            }
            for (size_t i = 0; i < pts.size(); ++i) {
                auto bd = g.history[i].badge;
                if (bd == badges::MB_BLUNDER || bd == badges::MB_MISTAKE || bd == badges::MB_BRILLIANT) {
                    Color dotClr = (bd == badges::MB_BRILLIANT) ? Color(255, 20, 184, 166)
                                 : (bd == badges::MB_MISTAKE)   ? Color(255, 245, 158, 11)
                                                                : Color(255, 239, 68, 68);
                    SolidBrush db(dotClr);
                    gfx.FillEllipse(&db, pts[i].X - 3.5f, pts[i].Y - 3.5f, 7.0f, 7.0f);
                }
            }
        } else {
            SelectObject(memDC, g.fontSmall);
            SetTextColor(memDC, RGB(105, 118, 138));
            RECT egEmpty{gX, gY, gX + gW, gY + gH};
            DrawTextW(memDC, L"Eval grafiği hamle yaptıkça burada çizilecek", -1, &egEmpty, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    } else {
        // --- AYARLAR TAB ---
        SelectObject(memDC, g.fontBold);
        SetTextColor(memDC, CLR_TEXT);
        RECT hRc{px + 14, g.lm.cardY + 10, px + pw - 14, g.lm.cardY + 28};
        DrawTextW(memDC, L"OYUN & MOTOR AYARLARI", -1, &hRc, DT_LEFT | DT_SINGLELINE);

        SelectObject(memDC, g.fontSmall);
        SetTextColor(memDC, CLR_MUTED);
        RECT eloLbl{px + 160, g.lm.cardY + 38, px + 192, g.lm.cardY + 56};
        DrawTextW(memDC, L"Elo:", -1, &eloLbl, DT_RIGHT | DT_SINGLELINE);

        RECT clkLbl{px + 164, g.lm.cardY + 70, px + pw - 14, g.lm.cardY + 88};
        DrawTextW(memDC, L"Zaman Kontrolü (AI / Canlı)", -1, &clkLbl, DT_LEFT | DT_SINGLELINE);

        RECT pathRc{px + 14, g.lm.cardY + 128, px + pw - 14, g.lm.cardY + g.lm.cardH - 12};
        std::wstring activeEng = ((g.targetElo > 1800) && g.useStockfish)
            ? (L"Stockfish UCI (1801–3200)\r\n" + g.sf.exePath)
            : L"Wolimz Engine • Human (200–1800)";
        std::wstring pInfo = L"Aktif Motor: " + activeEng +
            L"\r\n\r\nOtomatik Geçiş:\r\n• 200–1800 Elo → Wolimz Engine (insan benzeri)\r\n• 1801–3200 Elo → Stockfish UCI" +
            (g.useStockfish ? L" (hazır)" : L" (bulunamadı)") +
            L"\r\n\r\nRank: " + badges::eloToTierLabel(g.targetElo) +
            L" (Elo " + std::to_wstring(g.targetElo) + L") — config.ini içine kaydedilir.";
        DrawTextW(memDC, pInfo.c_str(), -1, &pathRc, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS);
    }

    // 7) Lower Right Move History Card (Always Visible)
    drawRoundedRect(gfx, (float)px, (float)g.lm.histY, (float)pw, (float)g.lm.histH, 8.0f,
                    Color(255, 29, 33, 39), Color(255, 50, 57, 68), 1.0f);
    std::wstring opHdr = L"Hamle Geçmişi";
    if (g.selectedOpening >= 0 && g.selectedOpening < (int)g.openings.size()) {
        opHdr = std::wstring(g.openings[g.selectedOpening].eco) + L"  " + g.openings[g.selectedOpening].name;
    }
    SelectObject(memDC, g.fontBold);
    SetTextColor(memDC, CLR_TEXT);
    RECT ohRc{px + 12, g.lm.histY + 6, px + pw - 12, g.lm.histY + 26};
    DrawTextW(memDC, opHdr.c_str(), -1, &ohRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    SelectObject(memDC, oldF);
    BitBlt(hdc, 0, 0, cw, ch, memDC, 0, 0, SRCCOPY);
}

static bool seqEqual(const std::vector<chess::Move>& a, const std::vector<chess::Move>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) if (!(a[i] == b[i])) return false;
    return true;
}

static void runScreenSync(bool immediate = false) {
    if (!g.regionSet) return;
    reader::CapturedBoard cap = reader::captureAndClassify(g.boardRegion, g.flipped);
    if (!cap.valid) return;

    int curMM = reader::boardOccupancyMismatch(g.board, cap.grid);
    g.lastMismatch = curMM;

    if (curMM == 0) {
        g.pendingSeq.clear();
        g.pendingCount = 0;
        if (immediate) {
            g.statusText = L"Tahta güncel (0 sapma).";
            InvalidateRect(g.hwnd, nullptr, FALSE);
        }
        return;
    }

    std::vector<chess::Move> seq;
    int newMM = 999;
    bool found = reader::findSyncMoveSequence(g.board, cap.grid, seq, newMM, 6);

    if (found) {
        if (immediate) {
            commitMoveBatch(seq, true);
            g.lastMismatch = newMM;
            return;
        }
        if (seqEqual(g.pendingSeq, seq)) {
            g.pendingCount++;
            if (g.pendingCount >= 2) {
                commitMoveBatch(seq, true);
                g.lastMismatch = newMM;
            }
        } else {
            g.pendingSeq = std::move(seq);
            g.pendingCount = 1;
        }
    } else {
        g.pendingSeq.clear();
        g.pendingCount = 0;
        if (immediate && curMM > 6 && cap.occCount >= 2) {
            chess::Board rebuilt = reader::reconstructMidGameBoard(cap, g.myColor);
            g.board = rebuilt;
            g.history.clear();
            g.historyUCI.clear();
            recountBadges();
            refreshHistoryList();
            g.lastFrom = g.lastTo = -1;
            g.lastBadge = badges::MB_NONE;
            g.selectedSq = -1;
            g.legalForSelected.clear();
            g.lastMismatch = reader::boardOccupancyMismatch(g.board, cap.grid);
            int wCnt = 0, bCnt = 0;
            for (int i = 0; i < 64; ++i) {
                if (g.board.sq[i] != chess::EMPTY) {
                    if (chess::isWhite(g.board.sq[i])) wCnt++;
                    else bCnt++;
                }
            }
            g.statusText = L"Oyun ortası kuruldu (B:" + std::to_wstring(wCnt) +
                           L" S:" + std::to_wstring(bCnt) + L") — sağ tıkla düzelt.";
            startEngineSearch();
            InvalidateRect(g.hwnd, nullptr, FALSE);
        }
    }
}

static void createControls(HWND hwnd) {
    HINSTANCE hi = GetModuleHandleW(nullptr);

    g.btnAutoWin = CreateWindowW(L"BUTTON", L"Oto Pencere",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 90, 26, hwnd, (HMENU)ID_BTN_AUTO_WINDOW, hi, nullptr);
    g.btnSelect = CreateWindowW(L"BUTTON", L"Elle Seç",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 74, 26, hwnd, (HMENU)ID_BTN_SELECT_BOARD, hi, nullptr);
    g.btnTrack = CreateWindowW(L"BUTTON", L"Takip: KAP",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 80, 26, hwnd, (HMENU)ID_BTN_TRACK_TOGGLE, hi, nullptr);
    g.btnSyncNow = CreateWindowW(L"BUTTON", L"Senkron",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 64, 26, hwnd, (HMENU)ID_BTN_SYNC_NOW, hi, nullptr);
    g.btnFlip = CreateWindowW(L"BUTTON", L"Çevir",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 56, 26, hwnd, (HMENU)ID_BTN_FLIP, hi, nullptr);
    g.btnVsAI = CreateWindowW(L"BUTTON", g.vsAIMode ? L"AI: AÇIK" : L"AI: KAP",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 74, 26, hwnd, (HMENU)ID_BTN_VS_AI, hi, nullptr);

    g.btnReset = CreateWindowW(L"BUTTON", L"« Sıfırla",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 80, 25, hwnd, (HMENU)ID_BTN_RESET, hi, nullptr);
    g.btnUndo = CreateWindowW(L"BUTTON", L"‹ Geri Al",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 80, 25, hwnd, (HMENU)ID_BTN_UNDO, hi, nullptr);

    g.chkStreamproof = CreateWindowW(L"BUTTON", L"Streamproof (Gizle)",
        WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 0, 0, 160, 22, hwnd, (HMENU)ID_CHK_STREAMPROOF, hi, nullptr);
    SendMessageW(g.chkStreamproof, BM_SETCHECK, g.streamproof ? BST_CHECKED : BST_UNCHECKED, 0);

    g.chkTopmost = CreateWindowW(L"BUTTON", L"Üstte Tut",
        WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 0, 0, 100, 22, hwnd, (HMENU)ID_CHK_TOPMOST, hi, nullptr);
    SendMessageW(g.chkTopmost, BM_SETCHECK, g.topmost ? BST_CHECKED : BST_UNCHECKED, 0);

    g.comboColor = CreateWindowW(L"COMBOBOX", L"",
        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST, 0, 0, 148, 120, hwnd, (HMENU)ID_COMBO_COLOR, hi, nullptr);
    SendMessageW(g.comboColor, CB_ADDSTRING, 0, (LPARAM)L"Rengim: Beyaz");
    SendMessageW(g.comboColor, CB_ADDSTRING, 0, (LPARAM)L"Rengim: Siyah");
    SendMessageW(g.comboColor, CB_SETCURSEL, g.myColor == chess::BLACK ? 1 : 0, 0);

    g.editElo = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"1200",
        WS_CHILD | WS_VISIBLE | ES_NUMBER | ES_CENTER, 0, 0, 64, 24, hwnd, (HMENU)ID_EDIT_ELO, hi, nullptr);

    g.btnApplyElo = CreateWindowW(L"BUTTON", L"Uygula",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 64, 24, hwnd, (HMENU)ID_BTN_APPLY_ELO, hi, nullptr);

    g.listOpenings = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 0, 0, 280, 120, hwnd, (HMENU)ID_LIST_OPENINGS, hi, nullptr);

    g.listHistory = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 0, 0, 280, 120, hwnd, (HMENU)ID_LIST_HISTORY, hi, nullptr);

    g.editOpenSearch = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 200, 22, hwnd, (HMENU)ID_EDIT_OPENSEARCH, hi, nullptr);
    g.btnFavOpen = CreateWindowW(L"BUTTON", L"★",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 32, 24, hwnd, (HMENU)ID_BTN_FAV_OPEN, hi, nullptr);

    g.btnHint = CreateWindowW(L"BUTTON", L"İpucu",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 80, 25, hwnd, (HMENU)ID_BTN_HINT, hi, nullptr);
    g.btnThreat = CreateWindowW(L"BUTTON", L"Tehdit",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 80, 25, hwnd, (HMENU)ID_BTN_THREAT, hi, nullptr);
    g.btnTrainer = CreateWindowW(L"BUTTON", L"Hata Antrenmanı",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 134, 26, hwnd, (HMENU)ID_BTN_TRAINER, hi, nullptr);

    g.comboClock = CreateWindowW(L"COMBOBOX", L"",
        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST, 0, 0, 142, 130, hwnd, (HMENU)ID_COMBO_CLOCK, hi, nullptr);
    SendMessageW(g.comboClock, CB_ADDSTRING, 0, (LPARAM)L"Süre: Süresiz");
    SendMessageW(g.comboClock, CB_ADDSTRING, 0, (LPARAM)L"Süre: 1+0 Bullet");
    SendMessageW(g.comboClock, CB_ADDSTRING, 0, (LPARAM)L"Süre: 3+2 Blitz");
    SendMessageW(g.comboClock, CB_ADDSTRING, 0, (LPARAM)L"Süre: 5+0 Blitz");
    SendMessageW(g.comboClock, CB_ADDSTRING, 0, (LPARAM)L"Süre: 10+0 Rapid");
    SendMessageW(g.comboClock, CB_SETCURSEL, g.clockPreset, 0);

    g.btnAnalysis = CreateWindowW(L"BUTTON", L"Detaylı Rapor",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 110, 26, hwnd, (HMENU)ID_BTN_ANALYSIS, hi, nullptr);

    g.btnPatchNotes = CreateWindowW(L"BUTTON", L"Patch Notes",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 78, 22, hwnd, (HMENU)ID_BTN_PATCH_NOTES, hi, nullptr);

    g.btnUpdate = CreateWindowW(L"BUTTON", L"Update",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 58, 22, hwnd, (HMENU)ID_BTN_UPDATE, hi, nullptr);

    HWND roundBtns[] = { g.btnAutoWin, g.btnSelect, g.btnTrack, g.btnSyncNow, g.btnFlip, g.btnVsAI, g.btnUndo, g.btnReset, g.btnApplyElo };
    for (HWND h : roundBtns) {
        LONG_PTR st = GetWindowLongPtrW(h, GWL_STYLE);
        SetWindowLongPtrW(h, GWL_STYLE, (st & ~BS_TYPEMASK) | BS_OWNERDRAW);
    }

    HWND all[] = { g.btnAutoWin, g.btnSelect, g.btnTrack, g.btnSyncNow, g.btnFlip, g.btnVsAI, g.btnHint, g.btnThreat,
                   g.btnUndo, g.btnReset, g.btnTrainer, g.editOpenSearch, g.btnFavOpen, g.comboClock,
                   g.chkStreamproof, g.chkTopmost, g.comboColor, g.editElo, g.btnApplyElo, g.listOpenings,
                   g.btnAnalysis, g.btnPatchNotes, g.btnUpdate };
    for (HWND h : all) SendMessageW(h, WM_SETFONT, (WPARAM)g.fontSmall, TRUE);
    SendMessageW(g.listHistory, WM_SETFONT, (WPARAM)g.fontMono, TRUE);

    reloadOpeningsForColor();
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            g.hwnd = hwnd;
            g.brushBg = CreateSolidBrush(CLR_BG);
            g.brushPanel = CreateSolidBrush(CLR_PANEL);
            g.brushCard2 = CreateSolidBrush(CLR_CARD2);
            g.fontTitle = CreateFontW(18, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
            g.fontBold = CreateFontW(13, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
            g.fontBody = CreateFontW(13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
            g.fontSmall = CreateFontW(12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
            g.fontMono = CreateFontW(12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, FIXED_PITCH, L"Consolas");

            g.useStockfish = g.sf.detectAndStart(getConfigPath());
            g.searchDepth = badges::eloToDepth(g.targetElo);
            createControls(hwnd);
            SetWindowTextW(g.editElo, std::to_wstring(g.targetElo).c_str());

            RECT cr{}; GetClientRect(hwnd, &cr);
            computeLayout(cr.right, cr.bottom);
            layoutControls();

            BOOL dark = TRUE;
            DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
            applyStreamproof(hwnd, g.streamproof);
            applyTopmost(hwnd, g.topmost);

            if (g.useStockfish) g.statusText = L"Stockfish UCI bağlandı — hazır.";
            applyClockPreset(g.clockPreset, true);
            SetTimer(hwnd, ID_TIMER_TRACK, 220, nullptr);
            SetTimer(hwnd, ID_TIMER_CLOCK, 1000, nullptr);
            startEngineSearch();
            return 0;
        }
        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
            mmi->ptMinTrackSize.x = 780;
            mmi->ptMinTrackSize.y = 500;
            return 0;
        }
        case WM_SIZE: {
            int cw = LOWORD(lp), ch = HIWORD(lp);
            if (cw > 100 && ch > 100) {
                computeLayout(cw, ch);
                layoutControls();
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN: {
            HDC hdc = (HDC)wp;
            SetBkMode(hdc, OPAQUE);
            SetBkColor(hdc, CLR_PANEL);
            SetTextColor(hdc, CLR_TEXT);
            return (LRESULT)g.brushPanel;
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX: {
            HDC hdc = (HDC)wp;
            SetBkColor(hdc, CLR_CARD2);
            SetTextColor(hdc, CLR_TEXT);
            return (LRESULT)g.brushCard2;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            int code = HIWORD(wp);
            if (id == ID_BTN_AUTO_WINDOW) {
                auto wins = winfind::enumerateVisibleWindows(hwnd);
                if (wins.empty()) {
                    g.statusText = L"Açık pencere bulunamadı.";
                    InvalidateRect(hwnd, nullptr, FALSE);
                    break;
                }
                HMENU menu = CreatePopupMenu();
                size_t maxItems = std::min<size_t>(20, wins.size());
                for (size_t i = 0; i < maxItems; ++i) {
                    std::wstring label = wins[i].title;
                    if (label.size() > 64) label = label.substr(0, 61) + L"...";
                    AppendMenuW(menu, MF_STRING, 1000 + i, label.c_str());
                }
                RECT br{}; GetWindowRect(g.btnAutoWin, &br);
                int chosen = (int)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN,
                                                 br.left, br.bottom + 2, 0, hwnd, nullptr);
                DestroyMenu(menu);
                if (chosen >= 1000 && chosen < 1000 + (int)maxItems) {
                    const auto& wInfo = wins[chosen - 1000];
                    RECT wr{};
                    if (!GetWindowRect(wInfo.hwnd, &wr)) wr = wInfo.rect;
                    RECT foundBoard{};
                    double score = 0.0;
                    ShowWindow(hwnd, SW_HIDE);
                    Sleep(120);
                    bool found = winfind::autoDetectBoardInWindow(wr, foundBoard, score);
                    ShowWindow(hwnd, SW_SHOW);
                    applyStreamproof(hwnd, g.streamproof);
                    applyTopmost(hwnd, g.topmost);
                    if (found) {
                        g.boardRegion = foundBoard;
                        g.regionSet = true;
                        g.tracking = true;
                        SetWindowTextW(g.btnTrack, L"Takip: AÇIK");
                        g.statusText = L"Oto bulundu — senkronlanıyor...";
                        runScreenSync(true);
                    } else {
                        g.statusText = L"Tahta bulunamadı. 'Elle Seç' deneyin.";
                    }
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            } else if (id == ID_BTN_SELECT_BOARD) {
                bool wasTracking = g.tracking;
                g.tracking = false;
                SetWindowTextW(g.btnTrack, L"Takip: KAP");
                ShowWindow(hwnd, SW_HIDE);
                Sleep(150);
                RECT sel{};
                bool ok = reader::selectBoardRegionInteractive(hwnd, sel);
                ShowWindow(hwnd, SW_SHOW);
                applyStreamproof(hwnd, g.streamproof);
                applyTopmost(hwnd, g.topmost);
                if (ok) {
                    g.boardRegion = sel;
                    g.regionSet = true;
                    g.tracking = true;
                    SetWindowTextW(g.btnTrack, L"Takip: AÇIK");
                    runScreenSync(true);
                } else if (wasTracking) {
                    g.tracking = true;
                    SetWindowTextW(g.btnTrack, L"Takip: AÇIK");
                }
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (id == ID_BTN_TRACK_TOGGLE) {
                if (!g.regionSet) {
                    g.statusText = L"Önce 'Oto Pencere' veya 'Elle Seç' kullanın.";
                    InvalidateRect(hwnd, nullptr, FALSE);
                    break;
                }
                g.tracking = !g.tracking;
                g.pendingSeq.clear();
                g.pendingCount = 0;
                SetWindowTextW(g.btnTrack, g.tracking ? L"Takip: AÇIK" : L"Takip: KAP");
                g.statusText = g.tracking ? L"Canlı takip aktif." : L"Takip duraklatıldı.";
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (id == ID_BTN_SYNC_NOW) {
                if (!g.regionSet) {
                    g.statusText = L"Önce tahtayı seçin.";
                    InvalidateRect(hwnd, nullptr, FALSE);
                    break;
                }
                runScreenSync(true);
            } else if (id == ID_BTN_FLIP) {
                g.flipped = !g.flipped;
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (id == ID_BTN_VS_AI) {
                g.vsAIMode = !g.vsAIMode;
                g.aiPending = false;
                g.gameOverShown = false;
                SetWindowTextW(g.btnVsAI, g.vsAIMode ? L"AI: AÇIK" : L"AI: KAP");
                saveConfig();
                g.statusText = g.vsAIMode
                    ? (L"AI Modu aktif (Elo " + std::to_wstring(g.targetElo) + L") — sıranız gelince oynayın.")
                    : L"AI Modu kapatıldı.";
                if (g.vsAIMode) triggerAIIfNeeded();
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (id == ID_BTN_UNDO) {
                undoLastMove();
            } else if (id == ID_BTN_RESET) {
                resetGame();
            } else if (id == ID_CHK_STREAMPROOF) {
                g.streamproof = (SendMessageW(g.chkStreamproof, BM_GETCHECK, 0, 0) == BST_CHECKED);
                applyStreamproof(hwnd, g.streamproof);
                saveConfig();
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (id == ID_CHK_TOPMOST) {
                g.topmost = (SendMessageW(g.chkTopmost, BM_GETCHECK, 0, 0) == BST_CHECKED);
                applyTopmost(hwnd, g.topmost);
                saveConfig();
            } else if (id == ID_COMBO_COLOR && code == CBN_SELCHANGE) {
                int sel = (int)SendMessageW(g.comboColor, CB_GETCURSEL, 0, 0);
                g.myColor = (sel == 1) ? chess::BLACK : chess::WHITE;
                g.flipped = (g.myColor == chess::BLACK);
                reloadOpeningsForColor();
                saveConfig();
                g.statusText = (g.myColor == chess::BLACK) ? L"Renk: Siyah (Top 10 Savunma)" : L"Renk: Beyaz (Top 10 Açılış)";
                if (g.vsAIMode) triggerAIIfNeeded();
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (id == ID_BTN_APPLY_ELO) {
                wchar_t buf[16]{};
                GetWindowTextW(g.editElo, buf, 16);
                int val = _wtoi(buf);
                g.targetElo = std::clamp(val > 0 ? val : 1200, 200, 3200);
                SetWindowTextW(g.editElo, std::to_wstring(g.targetElo).c_str());
                saveConfig();
                g.searchDepth = badges::eloToDepth(g.targetElo);
                g.statusText = L"Elo kaydedildi: " + std::to_wstring(g.targetElo) + L" (" + badges::eloToTierLabel(g.targetElo) + L")";
                startEngineSearch();
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (id == ID_BTN_HINT) {
                if (g.hasEloPick && !g.eloPick.move.isNull()) {
                    g.hintMove = g.eloPick.move;
                    g.hintStage = (g.hintStage + 1) % 3;
                    if (g.hintStage == 1) g.statusText = L"İpucu (1/2): Önce işaretli taşı oyna!";
                    else if (g.hintStage == 2) g.statusText = L"İpucu (2/2): " + utf8ToWide(g.eloPick.san);
                    else g.statusText = L"İpucu gizlendi.";
                } else {
                    g.statusText = L"İpucu için motor hesaplıyor...";
                }
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (id == ID_BTN_THREAT) {
                g.showThreat = !g.showThreat;
                if (g.showThreat) {
                    computeThreatNow();
                    g.statusText = g.threatSAN.empty()
                        ? L"Belirgin anlık tehdit yok."
                        : (L"⚠ Rakip tehdidi: " + utf8ToWide(g.threatSAN));
                } else {
                    g.statusText = L"Tehdit oku gizlendi.";
                }
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (id == ID_EDIT_OPENSEARCH && code == EN_CHANGE) {
                wchar_t sb[128]{};
                GetWindowTextW(g.editOpenSearch, sb, 128);
                g.openingSearch = sb;
                refreshOpeningsList();
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (id == ID_BTN_FAV_OPEN) {
                if (g.selectedOpening >= 0 && g.selectedOpening < (int)g.openings.size()) {
                    toggleFavOpening(g.openings[g.selectedOpening].eco);
                    refreshOpeningsList();
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            } else if (id == ID_COMBO_CLOCK && code == CBN_SELCHANGE) {
                int sel = (int)SendMessageW(g.comboClock, CB_GETCURSEL, 0, 0);
                applyClockPreset(sel, true);
                saveConfig();
                g.statusText = (sel == 0) ? L"Süre kontrolü kapatıldı." : L"Zaman kontrolü güncellendi.";
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (id == ID_BTN_TRAINER) {
                if (g.trainerActive) {
                    g.trainerActive = false;
                    if (g.hasSavedBoard) { g.board = g.savedGameBoard; g.hasSavedBoard = false; }
                    SetWindowTextW(g.btnTrainer, L"Hata Antrenmanı");
                    g.statusText = L"Hata antrenmanı kapatıldı.";
                    startEngineSearch();
                } else if (g.mistakes.empty()) {
                    MessageBoxW(hwnd, L"Henüz kayıtlı büyük hata (? / \?\?) yok!\nOyna, hataların otomatik antrenmana eklensin.", L"Wolim Coach", MB_OK | MB_ICONINFORMATION);
                } else {
                    g.savedGameBoard = g.board;
                    g.hasSavedBoard = true;
                    g.trainerActive = true;
                    g.trainerIdx = 0;
                    g.board = g.mistakes[0].beforeBoard;
                    g.lastFrom = g.lastTo = -1;
                    g.lastBadge = badges::MB_NONE;
                    SetWindowTextW(g.btnTrainer, L"Oyuna Dön");
                    g.statusText = L"Antrenman: " + std::to_wstring(g.mistakes[0].moveNum) +
                                   L". hamlede " + utf8ToWide(g.mistakes[0].playedSAN) + L" yerine daha iyi ne vardı?";
                }
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (id == ID_LIST_OPENINGS && code == LBN_SELCHANGE) {
                int sel = (int)SendMessageW(g.listOpenings, LB_GETCURSEL, 0, 0);
                if (sel >= 0 && sel < (int)g.filteredOpenIdx.size()) {
                    g.selectedOpening = g.filteredOpenIdx[sel];
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            } else if (id == ID_LIST_HISTORY && code == LBN_SELCHANGE) {
                int row = (int)SendMessageW(g.listHistory, LB_GETCURSEL, 0, 0);
                if (row >= 0) {
                    size_t wIdx = size_t(row) * 2;
                    size_t bIdx = wIdx + 1;
                    std::wstring msg;
                    if (wIdx < g.history.size() && g.history[wIdx].cpLoss >= 30) {
                        msg = std::to_wstring(row + 1) + L"." + utf8ToWide(g.history[wIdx].san) +
                              L" (" + badges::badgeNameTR(g.history[wIdx].badge) + L")";
                        if (!g.history[wIdx].bestAltSAN.empty()) msg += L" → İyi: " + utf8ToWide(g.history[wIdx].bestAltSAN);
                    } else if (bIdx < g.history.size() && g.history[bIdx].cpLoss >= 30) {
                        msg = std::to_wstring(row + 1) + L"..." + utf8ToWide(g.history[bIdx].san) +
                              L" (" + badges::badgeNameTR(g.history[bIdx].badge) + L")";
                        if (!g.history[bIdx].bestAltSAN.empty()) msg += L" → İyi: " + utf8ToWide(g.history[bIdx].bestAltSAN);
                    }
                    if (!msg.empty()) {
                        g.statusText = msg;
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                }
            } else if (id == ID_BTN_ANALYSIS) {
                showAnalysisSummary(hwnd);
            } else if (id == ID_BTN_PATCH_NOTES) {
                showPatchNotesWindow(hwnd);
            } else if (id == ID_BTN_UPDATE) {
                saveConfig();
                wchar_t exePath[MAX_PATH]{};
                GetModuleFileNameW(nullptr, exePath, MAX_PATH);
                std::wstring dir(exePath);
                size_t slash = dir.find_last_of(L"\\/");
                if (slash != std::wstring::npos) dir = dir.substr(0, slash);
                std::wstring bat = dir + L"\\update.bat";
                ShellExecuteW(hwnd, L"open", bat.c_str(), nullptr, dir.c_str(), SW_SHOWNORMAL);
                PostMessageW(hwnd, WM_CLOSE, 0, 0);
            }
            return 0;
        }
        case WM_LBUTTONDOWN: {
            int mx = (short)LOWORD(lp);
            int my = (short)HIWORD(lp);

            // Check left icon rail clicks (single unified menu button -> popup)
            if (mx >= 0 && mx < g.lm.railW) {
                if (my >= 46 && my <= 78) {
                    HMENU menu = CreatePopupMenu();
                    const wchar_t* names[4] = { L"Analiz", L"Açılışlar", L"Rapor", L"Ayarlar" };
                    for (int i = 0; i < 4; ++i) {
                        UINT fl = MF_STRING | (g.activeTab == i ? MF_CHECKED : 0);
                        AppendMenuW(menu, fl, 3000 + i, names[i]);
                    }
                    POINT pt{ g.lm.railW + 2, 46 };
                    ClientToScreen(hwnd, &pt);
                    int cmd = (int)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, pt.x, pt.y, 0, hwnd, nullptr);
                    DestroyMenu(menu);
                    if (cmd >= 3000 && cmd <= 3003) {
                        g.activeTab = cmd - 3000;
                        updateTabVisibility();
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                    return 0;
                }
                if (my >= g.lm.ch - 42 && my <= g.lm.ch - 10) {
                    showPatchNotesWindow(hwnd);
                    return 0;
                }
                return 0;
            }

            // Check right panel tab clicks
            if (mx >= g.lm.panelX && mx < g.lm.panelX + g.lm.panelW &&
                my >= g.lm.tabY && my <= g.lm.tabY + g.lm.tabH) {
                int tw = g.lm.panelW / 4;
                int t = std::clamp((mx - g.lm.panelX) / tw, 0, 3);
                g.activeTab = t;
                updateTabVisibility();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }

            // Check MultiPV line click in Analiz tab
            if (g.activeTab == 0 && mx >= g.lm.panelX + 10 && mx <= g.lm.panelX + g.lm.panelW - 10) {
                int pvStartY = g.lm.cardY + 10 + 56;
                int pvRowH = 38;
                for (int i = 0; i < 3; ++i) {
                    int ry = pvStartY + i * (pvRowH + 5);
                    if (my >= ry && my <= ry + pvRowH) {
                        g.selectedPV = i;
                        InvalidateRect(hwnd, nullptr, FALSE);
                        return 0;
                    }
                }
            }

            // Check chess board click
            int sq = hitTestSquare(mx, my);
            if (sq < 0) return 0;

            if (g.selectedSq >= 0) {
                for (const auto& m : g.legalForSelected) {
                    if (m.to == sq && (m.promo == 0 || m.promo == 5)) {
                        if (g.trainerActive && g.trainerIdx >= 0 && g.trainerIdx < (int)g.mistakes.size()) {
                            const auto& mi = g.mistakes[g.trainerIdx];
                            g.selectedSq = -1; g.legalForSelected.clear();
                            if (m == mi.bestMove) {
                                g.trainerIdx++;
                                if (g.trainerIdx >= (int)g.mistakes.size()) {
                                    MessageBoxW(hwnd, L"Tebrikler! Tüm hatalarını doğru çözdün.", L"Wolim Coach Antrenman", MB_OK | MB_ICONINFORMATION);
                                    g.trainerActive = false;
                                    if (g.hasSavedBoard) { g.board = g.savedGameBoard; g.hasSavedBoard = false; }
                                    SetWindowTextW(g.btnTrainer, L"Hata Antrenmanı");
                                    startEngineSearch();
                                } else {
                                    g.board = g.mistakes[g.trainerIdx].beforeBoard;
                                    g.statusText = L"Doğru! Sıradaki hata: " + std::to_wstring(g.mistakes[g.trainerIdx].moveNum) +
                                                   L". hamlede daha iyi ne vardı?";
                                }
                            } else {
                                g.statusText = L"Yanlış hamle — En iyi: " + utf8ToWide(mi.bestSAN) + L" (tekrar dene)";
                            }
                            InvalidateRect(hwnd, nullptr, FALSE);
                            return 0;
                        }
                        commitMove(m, false);
                        return 0;
                    }
                }
            }

            int p = g.board.sq[sq];
            if (p != chess::EMPTY && chess::pieceColor(p) == g.board.turn) {
                g.selectedSq = sq;
                g.legalForSelected.clear();
                for (const auto& m : g.board.genLegal()) {
                    if (m.from == sq) g.legalForSelected.push_back(m);
                }
            } else {
                g.selectedSq = -1;
                g.legalForSelected.clear();
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_RBUTTONDOWN: {
            int mx = (short)LOWORD(lp);
            int my = (short)HIWORD(lp);
            int sq = hitTestSquare(mx, my);
            if (sq < 0) return 0;

            HMENU menu = CreatePopupMenu();
            AppendMenuW(menu, MF_STRING, 2000, L"Boş Yap");
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(menu, MF_STRING, 2001, L"Beyaz Piyon");
            AppendMenuW(menu, MF_STRING, 2002, L"Beyaz At");
            AppendMenuW(menu, MF_STRING, 2003, L"Beyaz Fil");
            AppendMenuW(menu, MF_STRING, 2004, L"Beyaz Kale");
            AppendMenuW(menu, MF_STRING, 2005, L"Beyaz Vezir");
            AppendMenuW(menu, MF_STRING, 2006, L"Beyaz Şah");
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(menu, MF_STRING, 2007, L"Siyah Piyon");
            AppendMenuW(menu, MF_STRING, 2008, L"Siyah At");
            AppendMenuW(menu, MF_STRING, 2009, L"Siyah Fil");
            AppendMenuW(menu, MF_STRING, 2010, L"Siyah Kale");
            AppendMenuW(menu, MF_STRING, 2011, L"Siyah Vezir");
            AppendMenuW(menu, MF_STRING, 2012, L"Siyah Şah");
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(menu, MF_STRING, 2099, g.board.turn == chess::WHITE ? L"Sırayı Siyaha Geçir" : L"Sırayı Beyaza Geçir");

            POINT pt{mx, my};
            ClientToScreen(hwnd, &pt);
            int cmd = (int)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, pt.x, pt.y, 0, hwnd, nullptr);
            DestroyMenu(menu);

            if (cmd >= 2000 && cmd <= 2012) {
                g.board.sq[sq] = cmd - 2000;
                g.selectedSq = -1;
                g.legalForSelected.clear();
                g.statusText = L"Taş düzenlendi: " + utf8ToWide(chess::sqToStr(sq));
                startEngineSearch();
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (cmd == 2099) {
                g.board.turn = 1 - g.board.turn;
                g.statusText = (g.board.turn == chess::WHITE) ? L"Sıra: Beyaz" : L"Sıra: Siyah";
                startEngineSearch();
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (!g.trackingMouseLeave) {
                TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
                TrackMouseEvent(&tme);
                g.trackingMouseLeave = true;
            }
            int mx = (short)LOWORD(lp);
            int my = (short)HIWORD(lp);
            int newRail = -1, newTab = -1, newPV = -1;
            if (mx >= 0 && mx < g.lm.railW) {
                if (my >= 46 && my <= 78) newRail = 0;
                if (my >= g.lm.ch - 42 && my <= g.lm.ch - 10) newRail = 4;
            }
            if (mx >= g.lm.panelX && mx < g.lm.panelX + g.lm.panelW && my >= g.lm.tabY && my <= g.lm.tabY + g.lm.tabH) {
                int tw = g.lm.panelW / 4;
                if (tw > 0) newTab = std::clamp((mx - g.lm.panelX) / tw, 0, 3);
            }
            if (g.activeTab == 0 && mx >= g.lm.panelX + 10 && mx <= g.lm.panelX + g.lm.panelW - 10) {
                int pvStartY = g.lm.cardY + 10 + 56;
                int pvRowH = 38;
                for (int i = 0; i < 3; ++i) {
                    int ry = pvStartY + i * (pvRowH + 5);
                    if (my >= ry && my <= ry + pvRowH) newPV = i;
                }
            }
            bool railChg = (newRail != g.hoverRail);
            bool tabChg  = (newTab != g.hoverTab);
            bool pvChg   = (newPV != g.hoverPV);
            if (railChg || tabChg || pvChg) {
                g.hoverRail = newRail;
                g.hoverTab = newTab;
                g.hoverPV = newPV;
                if (railChg) {
                    RECT rc{0, 0, g.lm.railW, g.lm.ch};
                    InvalidateRect(hwnd, &rc, FALSE);
                }
                if (tabChg) {
                    RECT rc{g.lm.panelX, g.lm.tabY, g.lm.panelX + g.lm.panelW, g.lm.tabY + g.lm.tabH + 2};
                    InvalidateRect(hwnd, &rc, FALSE);
                }
                if (pvChg && g.activeTab == 0) {
                    RECT rc{g.lm.panelX + 8, g.lm.cardY + 60, g.lm.panelX + g.lm.panelW - 8, g.lm.cardY + 205};
                    InvalidateRect(hwnd, &rc, FALSE);
                }
            }
            return 0;
        }
        case WM_MOUSELEAVE: {
            g.trackingMouseLeave = false;
            bool railChg = (g.hoverRail != -1);
            bool tabChg  = (g.hoverTab != -1);
            bool pvChg   = (g.hoverPV != -1);
            g.hoverRail = g.hoverTab = g.hoverPV = -1;
            if (railChg) {
                RECT rc{0, 0, g.lm.railW, g.lm.ch};
                InvalidateRect(hwnd, &rc, FALSE);
            }
            if (tabChg) {
                RECT rc{g.lm.panelX, g.lm.tabY, g.lm.panelX + g.lm.panelW, g.lm.tabY + g.lm.tabH + 2};
                InvalidateRect(hwnd, &rc, FALSE);
            }
            if (pvChg && g.activeTab == 0) {
                RECT rc{g.lm.panelX + 8, g.lm.cardY + 60, g.lm.panelX + g.lm.panelW - 8, g.lm.cardY + 205};
                InvalidateRect(hwnd, &rc, FALSE);
            }
            return 0;
        }
        case WM_DRAWITEM: {
            auto* di = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
            if (!di || di->CtlType != ODT_BUTTON) break;
            Graphics gfx(di->hDC);
            gfx.SetSmoothingMode(SmoothingModeAntiAlias);
            RECT r = di->rcItem;
            float w = float(r.right - r.left), h = float(r.bottom - r.top);
            SolidBrush bgClear(Color(255, GetRValue(CLR_PANEL), GetGValue(CLR_PANEL), GetBValue(CLR_PANEL)));
            if (di->CtlID == ID_BTN_PATCH_NOTES || di->CtlID == ID_BTN_UPDATE) {
                bgClear.SetColor(Color(255, GetRValue(CLR_SIDEBAR), GetGValue(CLR_SIDEBAR), GetBValue(CLR_SIDEBAR)));
            } else if (di->CtlID == ID_BTN_AUTO_WINDOW || di->CtlID == ID_BTN_SELECT_BOARD ||
                       di->CtlID == ID_BTN_TRACK_TOGGLE || di->CtlID == ID_BTN_SYNC_NOW ||
                       di->CtlID == ID_BTN_VS_AI || di->CtlID == ID_BTN_FLIP) {
                bgClear.SetColor(Color(255, GetRValue(CLR_BG), GetGValue(CLR_BG), GetBValue(CLR_BG)));
            }
            gfx.FillRectangle(&bgClear, 0.0f, 0.0f, w, h);

            bool pressed = (di->itemState & ODS_SELECTED) != 0;
            Color fill(255, 34, 44, 60), border(255, 58, 72, 96);
            COLORREF txtClr = RGB(232, 240, 250);
            if (di->CtlID == ID_BTN_VS_AI && g.vsAIMode) { fill = Color(255, 76, 44, 130); border = Color(255, 167, 139, 250); }
            else if (di->CtlID == ID_BTN_TRACK_TOGGLE && g.tracking) { fill = Color(255, 18, 72, 54); border = Color(255, 16, 185, 129); }
            else if (di->CtlID == ID_BTN_HINT) { fill = Color(255, 68, 52, 20); border = Color(255, 245, 158, 11); txtClr = RGB(255, 224, 130); }
            else if (di->CtlID == ID_BTN_THREAT) { fill = Color(255, 72, 28, 32); border = Color(255, 239, 68, 68); txtClr = RGB(255, 165, 165); }
            else if (di->CtlID == ID_BTN_TRAINER) { fill = Color(255, 20, 62, 58); border = Color(255, 20, 184, 166); txtClr = RGB(140, 245, 225); }
            else if (di->CtlID == ID_BTN_UPDATE || di->CtlID == ID_BTN_APPLY_ELO) { fill = Color(255, 28, 68, 124); border = Color(255, 59, 130, 246); }
            else if (di->CtlID == ID_BTN_FAV_OPEN) { fill = Color(255, 48, 42, 22); border = Color(255, 245, 158, 11); txtClr = RGB(252, 211, 77); }
            if (pressed) { fill = Color(255, std::min(255, int(fill.GetR()) + 18), std::min(255, int(fill.GetG()) + 18), std::min(255, int(fill.GetB()) + 18)); }

            drawRoundedRect(gfx, 0.5f, 0.5f, w - 1.5f, h - 1.5f, 7.0f, fill, border, 1.0f);
            wchar_t btxt[128]{};
            GetWindowTextW(di->hwndItem, btxt, 128);
            SetBkMode(di->hDC, TRANSPARENT);
            SetTextColor(di->hDC, txtClr);
            SelectObject(di->hDC, g.fontSmall);
            DrawTextW(di->hDC, btxt, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            return TRUE;
        }
        case WM_TIMER:
            if (wp == ID_TIMER_TRACK && g.tracking && g.regionSet) runScreenSync(false);
            else if (wp == ID_TIMER_CLOCK && g.clockPreset > 0 && g.clockRunning && !g.gameOverShown && !g.trainerActive && !g.history.empty()) {
                if (g.board.turn == chess::WHITE) {
                    if (g.whiteTimeSec > 0) g.whiteTimeSec--;
                    if (g.whiteTimeSec == 0 && !g.clockFlagShown) {
                        g.clockFlagShown = true; g.clockRunning = false; g.aiPending = false;
                        MessageBoxW(hwnd, L"Beyazın süresi doldu! Kazanan: Siyah.", L"Wolim Coach — Süre Doldu", MB_OK | MB_ICONINFORMATION);
                    }
                } else {
                    if (g.blackTimeSec > 0) g.blackTimeSec--;
                    if (g.blackTimeSec == 0 && !g.clockFlagShown) {
                        g.clockFlagShown = true; g.clockRunning = false; g.aiPending = false;
                        MessageBoxW(hwnd, L"Siyahın süresi doldu! Kazanan: Beyaz.", L"Wolim Coach — Süre Doldu", MB_OK | MB_ICONINFORMATION);
                    }
                }
                RECT topClk{ g.lm.boardX - 2, g.lm.boardY - 24, g.lm.boardX + 66, g.lm.boardY };
                RECT botClk{ g.lm.boardX - 2, g.lm.boardY + g.lm.boardSize + 1, g.lm.boardX + 66, g.lm.boardY + g.lm.boardSize + 24 };
                InvalidateRect(hwnd, &topClk, FALSE);
                InvalidateRect(hwnd, &botClk, FALSE);
            } else if (wp == ID_TIMER_AI) {
                KillTimer(hwnd, ID_TIMER_AI);
            KillTimer(hwnd, ID_TIMER_CLOCK);
                if (!g.vsAIMode || g.board.turn == g.myColor || g.gameOverShown || g.trainerActive) {
                    g.aiPending = false;
                } else if (g.engineBusy || !g.hasEloPick) {
                    SetTimer(hwnd, ID_TIMER_AI, 180, nullptr);
                } else {
                    g.aiPending = false;
                    commitMoveBatch({g.eloPick.move}, false);
                    checkGameOver();
                }
            }
            return 0;
        case WM_ENGINE_DONE:
            if ((uint64_t)wp == g.searchGen.load()) {
                g.engineBusy = false;
                if (g.aiPending && g.vsAIMode && g.board.turn != g.myColor && !g.gameOverShown) {
                    int myClock = (g.board.turn == chess::WHITE) ? g.whiteTimeSec : g.blackTimeSec;
                    DWORD delayMs = (g.clockPreset > 0 && myClock <= 20) ? 180 : 420;
                    SetTimer(hwnd, ID_TIMER_AI, delayMs, nullptr);
                }
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT cr; GetClientRect(hwnd, &cr);
            drawMainScene(hdc, cr.right, cr.bottom);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_DESTROY:
            KillTimer(hwnd, ID_TIMER_TRACK);
            KillTimer(hwnd, ID_TIMER_AI);
            saveConfig();
            g.engine.stopFlag.store(true);
            g.sf.shutdown();
            DeleteObject(g.brushBg);
            DeleteObject(g.brushPanel);
            DeleteObject(g.brushCard2);
            DeleteObject(g.fontTitle);
            DeleteObject(g.fontBold);
            DeleteObject(g.fontBody);
            DeleteObject(g.fontSmall);
            DeleteObject(g.fontMono);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int nCmdShow) {
    GdiplusStartupInput gdipIn;
    ULONG_PTR gdipToken = 0;
    GdiplusStartup(&gdipToken, &gdipIn, nullptr);

    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

    int winX = CW_USEDEFAULT, winY = CW_USEDEFAULT, winW = 0, winH = 0;
    loadConfig(winX, winY, winW, winH);

    const wchar_t* cls = L"ChessCoachV6Cls";
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = cls;
    RegisterClassExW(&wc);

    RECT wr{0, 0, 1040, 640};
    DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN | WS_CLIPSIBLINGS;
    AdjustWindowRect(&wr, style, FALSE);
    int initW = (winW >= 780) ? winW : (wr.right - wr.left);
    int initH = (winH >= 500) ? winH : (wr.bottom - wr.top);

    HWND hwnd = CreateWindowExW(
        0, cls, L"Wolim Coach — Stockfish & Wolimz Engine (by Wolimz)",
        style, winX, winY, initW, initH,
        nullptr, nullptr, hInstance, nullptr);

    if (!hwnd) return 1;
    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    GdiplusShutdown(gdipToken);
    return (int)msg.wParam;
}
