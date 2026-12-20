#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <vector>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include "chess_engine.h"

namespace reader {

enum Occ : int {
    OCC_EMPTY = 0,
    OCC_WHITE = 1,
    OCC_BLACK = 2
};

struct RGB {
    double r = 0, g = 0, b = 0;
};

inline double colorDist(const RGB& a, const RGB& b) {
    double dr = a.r - b.r;
    double dg = a.g - b.g;
    double db = a.b - b.b;
    return std::sqrt(dr * dr + dg * dg + db * db);
}

inline double luminance(const RGB& c) {
    return 0.299 * c.r + 0.587 * c.g + 0.114 * c.b;
}

struct ShapeFeat {
    bool occupied = false;
    bool isHighlighted = false;
    double fgRatio = 0.0;      // foreground area fraction in center patch
    double topRatio = 0.0;     // top band fill
    double midRatio = 0.0;     // middle band fill
    double botRatio = 0.0;     // bottom band fill
    double asym = 0.0;         // left-right asymmetry (knights are asymmetric)
    double heightFrac = 0.0;   // vertical bounding height fraction
    double topWidthFrac = 0.0; // width of top band
};

struct CapturedBoard {
    Occ grid[64]{};
    ShapeFeat feat[64]{};
    bool valid = false;
    int width = 0;
    int height = 0;
    int occCount = 0;
};

struct SquareStats {
    bool occupied = false;
    bool isHighlighted = false;
    double avgFgLum = 0.0;
    double p75FgLum = 0.0;
    double fgRatio = 0.0;
    double edgeRatio = 0.0;
    ShapeFeat feat{};
};

// Capture screen region and classify each 8x8 square as EMPTY / WHITE / BLACK,
// plus extract normalized silhouette features for direct mid-game reconstruction.
inline CapturedBoard captureAndClassify(const RECT& rc, bool flipped) {
    CapturedBoard out;
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w < 80 || h < 80) return out;
    out.width = w;
    out.height = h;

    HDC hScreen = GetDC(nullptr);
    if (!hScreen) return out;
    HDC hMem = CreateCompatibleDC(hScreen);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP hBmp = CreateDIBSection(hScreen, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!hBmp || !bits) {
        if (hBmp) DeleteObject(hBmp);
        DeleteDC(hMem);
        ReleaseDC(nullptr, hScreen);
        return out;
    }

    HGDIOBJ oldObj = SelectObject(hMem, hBmp);
    BitBlt(hMem, 0, 0, w, h, hScreen, rc.left, rc.top, SRCCOPY);
    SelectObject(hMem, oldObj);

    const uint8_t* px = static_cast<const uint8_t*>(bits);
    auto getPx = [&](int x, int y) -> RGB {
        x = std::clamp(x, 0, w - 1);
        y = std::clamp(y, 0, h - 1);
        const uint8_t* p = px + (y * w + x) * 4;
        return {double(p[2]), double(p[1]), double(p[0])};
    };

    double sqW = double(w) / 8.0;
    double sqH = double(h) / 8.0;

    SquareStats stats[64];
    RGB sqBg[64];
    std::vector<double> lightR, lightG, lightB, darkR, darkG, darkB;
    std::vector<double> occLums;

    for (int vr = 0; vr < 8; ++vr) {
        for (int vc = 0; vc < 8; ++vc) {
            int br = flipped ? (7 - vr) : vr;
            int bc = flipped ? (7 - vc) : vc;
            int bIdx = chess::sqIndex(br, bc);

            int x0 = int(vc * sqW);
            int y0 = int(vr * sqH);

            // Sample clean corner pixels to estimate square's local background
            std::vector<RGB> corners;
            corners.push_back(getPx(x0 + int(sqW * 0.86), y0 + int(sqH * 0.12)));
            corners.push_back(getPx(x0 + int(sqW * 0.88), y0 + int(sqH * 0.50)));
            corners.push_back(getPx(x0 + int(sqW * 0.86), y0 + int(sqH * 0.78)));
            corners.push_back(getPx(x0 + int(sqW * 0.16), y0 + int(sqH * 0.12)));
            corners.push_back(getPx(x0 + int(sqW * 0.50), y0 + int(sqH * 0.08)));
            std::sort(corners.begin(), corners.end(), [](const RGB& a, const RGB& b) {
                return luminance(a) < luminance(b);
            });
            RGB refBg = corners[corners.size() / 2];
            sqBg[bIdx] = refBg;

            bool isLight = ((vr + vc) % 2 == 0);
            if (isLight) { lightR.push_back(refBg.r); lightG.push_back(refBg.g); lightB.push_back(refBg.b); }
            else { darkR.push_back(refBg.r); darkG.push_back(refBg.g); darkB.push_back(refBg.b); }

            // Normalized 16x16 silhouette grid inside center patch
            const int G = 16;
            bool mask[G][G]{};
            int fgCount = 0;
            int edgeCount = 0;
            std::vector<double> fgLums;

            for (int gy = 0; gy < G; ++gy) {
                int y = int(vr * sqH + sqH * (0.10 + 0.80 * (gy + 0.5) / G));
                for (int gx = 0; gx < G; ++gx) {
                    int x = int(vc * sqW + sqW * (0.14 + 0.72 * (gx + 0.5) / G));
                    RGB c = getPx(x, y);
                    int st = std::max(1, int(sqW * 0.03));
                    RGB cx1 = getPx(x + st, y);
                    RGB cy1 = getPx(x, y + st);
                    double lum = luminance(c);
                    double grad = std::abs(luminance(cx1) - lum) + std::abs(luminance(cy1) - lum);
                    double d = colorDist(c, refBg);

                    if (grad > 30.0) edgeCount++;
                    if (d > 34.0 || (d > 20.0 && grad > 26.0)) {
                        mask[gy][gx] = true;
                        fgCount++;
                        fgLums.push_back(lum);
                    }
                }
            }

            int total = G * G;
            double fgRatio = double(fgCount) / double(total);
            double edgeRatio = double(edgeCount) / double(total);

            SquareStats st;
            st.fgRatio = fgRatio;
            st.edgeRatio = edgeRatio;

            if (fgRatio >= 0.12 && edgeRatio >= 0.055 && fgLums.size() >= 10) {
                st.occupied = true;
                std::sort(fgLums.begin(), fgLums.end());
                double sum = 0.0;
                for (double v : fgLums) sum += v;
                st.avgFgLum = sum / fgLums.size();
                st.p75FgLum = fgLums[(fgLums.size() * 3) / 4];

                // Compute silhouette features
                int topCnt = 0, midCnt = 0, botCnt = 0;
                int minY = G, maxY = -1;
                int topMinX = G, topMaxX = -1;
                int symDiff = 0, symTot = 0;

                for (int gy = 0; gy < G; ++gy) {
                    for (int gx = 0; gx < G; ++gx) {
                        if (mask[gy][gx]) {
                            if (gy < minY) minY = gy;
                            if (gy > maxY) maxY = gy;
                            if (gy <= 4) {
                                topCnt++;
                                if (gx < topMinX) topMinX = gx;
                                if (gx > topMaxX) topMaxX = gx;
                            } else if (gy <= 10) {
                                midCnt++;
                            } else {
                                botCnt++;
                            }
                        }
                        if (gx < G / 2) {
                            bool m1 = mask[gy][gx];
                            bool m2 = mask[gy][G - 1 - gx];
                            if (m1 || m2) {
                                symTot++;
                                if (m1 != m2) symDiff++;
                            }
                        }
                    }
                }

                st.feat.occupied = true;
                st.feat.fgRatio = fgRatio;
                st.feat.topRatio = double(topCnt) / (5.0 * G);
                st.feat.midRatio = double(midCnt) / (6.0 * G);
                st.feat.botRatio = double(botCnt) / (5.0 * G);
                st.feat.asym = symTot > 0 ? double(symDiff) / double(symTot) : 0.0;
                st.feat.heightFrac = (maxY >= minY) ? double(maxY - minY + 1) / double(G) : 0.0;
                st.feat.topWidthFrac = (topMaxX >= topMinX) ? double(topMaxX - topMinX + 1) / double(G) : 0.0;

                occLums.push_back(st.avgFgLum);
            }
            stats[bIdx] = st;
        }
    }

    // Detect highlighted last-move squares by comparing corner bg against median light/dark board colors
    auto median = [](std::vector<double>& v) -> double {
        std::sort(v.begin(), v.end());
        return v[v.size() / 2];
    };
    RGB medLight{median(lightR), median(lightG), median(lightB)};
    RGB medDark{median(darkR), median(darkG), median(darkB)};

    for (int i = 0; i < 64; ++i) {
        int r = chess::sqRow(i), c = chess::sqCol(i);
        bool isLight = ((r + c) % 2 == 0);
        RGB boardRef = isLight ? medLight : medDark;
        if (colorDist(sqBg[i], boardRef) > 22.0) {
            stats[i].isHighlighted = true;
            stats[i].feat.isHighlighted = true;
        }
    }

    // Adaptive luminance clustering between dark and light pieces
    double threshold = 152.0;
    if (occLums.size() >= 6) {
        std::sort(occLums.begin(), occLums.end());
        double lowRef = occLums[occLums.size() / 5];
        double highRef = occLums[(occLums.size() * 4) / 5];
        if (highRef - lowRef > 40.0) {
            threshold = (lowRef + highRef) * 0.50;
        }
    }

    for (int i = 0; i < 64; ++i) {
        out.feat[i] = stats[i].feat;
        if (!stats[i].occupied) {
            out.grid[i] = OCC_EMPTY;
        } else {
            out.occCount++;
            if (stats[i].avgFgLum >= threshold || stats[i].p75FgLum >= threshold + 40.0) {
                out.grid[i] = OCC_WHITE;
            } else {
                out.grid[i] = OCC_BLACK;
            }
        }
    }

    DeleteObject(hBmp);
    DeleteDC(hMem);
    ReleaseDC(nullptr, hScreen);
    out.valid = true;
    return out;
}

inline int boardOccupancyMismatch(const chess::Board& b, const Occ grid[64]) {
    int diff = 0;
    for (int i = 0; i < 64; ++i) {
        int p = b.sq[i];
        Occ bo = (p == chess::EMPTY) ? OCC_EMPTY : (chess::isWhite(p) ? OCC_WHITE : OCC_BLACK);
        if (bo != grid[i]) diff++;
    }
    return diff;
}

// Reconstruct a full playable chess::Board directly from ANY mid-game screen capture.
// Places White & Black pieces using silhouette shape heuristics + chess piece count priors.
inline chess::Board reconstructMidGameBoard(const CapturedBoard& cap, int fallbackTurn) {
    chess::Board b;
    for (int i = 0; i < 64; ++i) b.sq[i] = chess::EMPTY;
    b.castling = 0;
    b.epSquare = -1;
    b.halfmove = 0;
    b.fullmove = 1;

    int lastMoveHighlightColor = -1;

    auto assignColorPieces = [&](int color) {
        Occ targetOcc = (color == chess::WHITE) ? OCC_WHITE : OCC_BLACK;
        int backRow = (color == chess::WHITE) ? 7 : 0;
        int pawnRow = (color == chess::WHITE) ? 6 : 1;

        std::vector<int> sqs;
        for (int i = 0; i < 64; ++i) {
            if (cap.grid[i] == targetOcc) {
                sqs.push_back(i);
                if (cap.feat[i].isHighlighted) {
                    lastMoveHighlightColor = color;
                }
            }
        }
        if (sqs.empty()) return;

        // Track assigned piece type per index (0=unassigned)
        std::vector<int> assigned(sqs.size(), 0);

        auto pickBest = [&](int pType, auto scoreFn) -> int {
            int bestIdx = -1;
            double bestScore = -1e9;
            for (size_t i = 0; i < sqs.size(); ++i) {
                if (assigned[i] != 0) continue;
                double s = scoreFn(sqs[i], cap.feat[sqs[i]]);
                if (s > bestScore) { bestScore = s; bestIdx = (int)i; }
            }
            if (bestIdx >= 0) assigned[bestIdx] = pType;
            return bestIdx;
        };

        // 1) Exactly 1 King (prefer back rank, e/g/c files, tall & wide crown)
        pickBest(6, [&](int sq, const ShapeFeat& f) {
            int r = chess::sqRow(sq), c = chess::sqCol(sq);
            double s = f.heightFrac * 4.0 + f.fgRatio * 3.0 + f.topRatio * 2.0 - f.asym * 2.0;
            if (r == backRow) s += 3.0;
            if (c == 4 || c == 6 || c == 2) s += 1.6;
            if (r == pawnRow) s -= 2.5;
            return s;
        });

        int rem = (int)sqs.size() - 1;
        if (rem > 0) {
            // 2) Up to 1 Queen (tallest remaining, wide top/crown, prefers d-file / center / back rank)
            if (rem >= 2) {
                double bestQ = -1e9;
                int bestQI = -1;
                for (size_t i = 0; i < sqs.size(); ++i) {
                    if (assigned[i] != 0) continue;
                    int sq = sqs[i];
                    const auto& f = cap.feat[sq];
                    int r = chess::sqRow(sq), c = chess::sqCol(sq);
                    double s = f.heightFrac * 3.2 + f.fgRatio * 3.0 + f.topWidthFrac * 2.2 - f.asym * 1.5;
                    if (r == backRow && c == 3) s += 2.0;
                    if (r == backRow) s += 0.6;
                    if (r == pawnRow) s -= 1.8;
                    if (s > bestQ) { bestQ = s; bestQI = (int)i; }
                }
                if (bestQI >= 0 && bestQ > 3.2) { assigned[bestQI] = 5; rem--; }
            }

            // 3) Up to 2 Rooks (strongly prefer corner/back-rank files a/h/f/d + wide flat top)
            for (int k = 0; k < 2 && rem > 0; ++k) {
                int idx = pickBest(4, [&](int sq, const ShapeFeat& f) {
                    int r = chess::sqRow(sq), c = chess::sqCol(sq);
                    double s = f.topWidthFrac * 2.5 + f.botRatio * 1.8 - f.asym * 1.8;
                    if (r == backRow && (c == 0 || c == 7)) s += 4.5;
                    else if (r == backRow && (c == 3 || c == 5)) s += 2.0;
                    else if (r == backRow) s += 0.6;
                    if (r == pawnRow) s -= 2.5;
                    return s;
                });
                if (idx >= 0) rem--;
            }

            // 4) Pawns & remaining minor pieces
            int maxPawns = std::min(8, rem);
            int targetPieces = (rem > 4) ? std::min(4, rem - 1) : 0;
            int pawnsNeeded = std::max(0, std::min(maxPawns, rem - targetPieces));

            int minorsToAssign = std::min(4, rem - pawnsNeeded);
            int knightsLeft = 2, bishopsLeft = 2;
            for (int k = 0; k < minorsToAssign && rem > 0; ++k) {
                int bestKn = -1; double bestKnS = -1e9;
                int bestBi = -1; double bestBiS = -1e9;
                for (size_t i = 0; i < sqs.size(); ++i) {
                    if (assigned[i] != 0) continue;
                    int sq = sqs[i];
                    const auto& f = cap.feat[sq];
                    int r = chess::sqRow(sq), c = chess::sqCol(sq);
                    double knS = f.asym * 4.0 + f.midRatio * 1.5;
                    double biS = f.heightFrac * 2.8 + f.topRatio * 1.5 - f.asym * 2.0;
                    if (r == backRow && (c == 1 || c == 6)) knS += 2.8;
                    if (r == backRow && (c == 2 || c == 5)) biS += 2.8;
                    if (r == pawnRow) { knS -= 2.0; biS -= 2.0; }
                    if (knS > bestKnS) { bestKnS = knS; bestKn = (int)i; }
                    if (biS > bestBiS) { bestBiS = biS; bestBi = (int)i; }
                }
                if (knightsLeft > 0 && bestKn >= 0 && (bishopsLeft == 0 || bestKnS >= bestBiS)) {
                    assigned[bestKn] = 2; knightsLeft--; rem--;
                } else if (bishopsLeft > 0 && bestBi >= 0) {
                    assigned[bestBi] = 3; bishopsLeft--; rem--;
                }
            }

            // Everything else becomes Pawn
            for (size_t i = 0; i < sqs.size(); ++i) {
                if (assigned[i] == 0) assigned[i] = 1;
            }
        }

        for (size_t i = 0; i < sqs.size(); ++i) {
            b.sq[sqs[i]] = chess::makePiece(color, assigned[i]);
        }
    };

    assignColorPieces(chess::WHITE);
    assignColorPieces(chess::BLACK);

    // Infer turn from highlighted last move square (whichever color just moved -> opponent's turn)
    if (lastMoveHighlightColor == chess::WHITE) b.turn = chess::BLACK;
    else if (lastMoveHighlightColor == chess::BLACK) b.turn = chess::WHITE;
    else b.turn = fallbackTurn;

    // Sensible castling rights if King & Rook sit on original squares
    if (b.sq[chess::sqIndex(7, 4)] == chess::WK) {
        if (b.sq[chess::sqIndex(7, 7)] == chess::WR) b.castling |= 0x1;
        if (b.sq[chess::sqIndex(7, 0)] == chess::WR) b.castling |= 0x2;
    }
    if (b.sq[chess::sqIndex(0, 4)] == chess::BK) {
        if (b.sq[chess::sqIndex(0, 7)] == chess::BR) b.castling |= 0x4;
        if (b.sq[chess::sqIndex(0, 0)] == chess::BR) b.castling |= 0x8;
    }
    return b;
}

// Finds a sequence of legal moves (1 to maxPlies) from `current` that matches `grid`.
inline bool findSyncMoveSequence(
    const chess::Board& current,
    const Occ grid[64],
    std::vector<chess::Move>& outSeq,
    int& outMismatch,
    int maxPlies = 6)
{
    outSeq.clear();
    int curMismatch = boardOccupancyMismatch(current, grid);
    outMismatch = curMismatch;
    if (curMismatch == 0) return false;

    auto occOf = [&](int p) -> Occ {
        return (p == chess::EMPTY) ? OCC_EMPTY : (chess::isWhite(p) ? OCC_WHITE : OCC_BLACK);
    };

    // 1-ply exact / strong match
    {
        chess::Board b = current;
        auto legal = b.genLegal();
        int bestMM = 999, secondMM = 999;
        chess::Move bestMove;
        chess::UndoState u;
        for (const auto& m : legal) {
            b.makeMove(m, u);
            int mm = boardOccupancyMismatch(b, grid);
            b.unmakeMove(m, u);
            if (mm < bestMM) { secondMM = bestMM; bestMM = mm; bestMove = m; }
            else if (mm < secondMM) { secondMM = mm; }
        }
        if (bestMM <= 2 && bestMM < curMismatch && bestMM < secondMM) {
            outSeq.push_back(bestMove);
            outMismatch = bestMM;
            return true;
        }
    }

    // Beam search up to maxPlies for multi-move catch-up
    struct Node {
        chess::Board board;
        std::vector<chess::Move> seq;
        int mismatch;
    };

    std::vector<Node> beam;
    beam.push_back({current, {}, curMismatch});

    int bestFoundMM = curMismatch;
    std::vector<chess::Move> bestFoundSeq;

    for (int depth = 1; depth <= maxPlies; ++depth) {
        std::vector<Node> nextBeam;
        for (const auto& node : beam) {
            chess::Board b = node.board;
            auto legal = b.genLegal();
            chess::UndoState u;
            for (const auto& m : legal) {
                int p = b.sq[m.from];
                Occ myOcc = occOf(p);
                bool srcLooksEmpty = (grid[m.from] == OCC_EMPTY);
                bool dstMatchesMe  = (grid[m.to] == myOcc);
                if (!srcLooksEmpty && !dstMatchesMe) continue;

                b.makeMove(m, u);
                int mm = boardOccupancyMismatch(b, grid);
                if (mm < node.mismatch) {
                    Node nxt;
                    nxt.board = b;
                    nxt.seq = node.seq;
                    nxt.seq.push_back(m);
                    nxt.mismatch = mm;
                    nextBeam.push_back(std::move(nxt));
                }
                b.unmakeMove(m, u);
            }
        }

        if (nextBeam.empty()) break;

        std::sort(nextBeam.begin(), nextBeam.end(), [](const Node& a, const Node& b) {
            return a.mismatch < b.mismatch;
        });

        if (nextBeam[0].mismatch < bestFoundMM) {
            bestFoundMM = nextBeam[0].mismatch;
            bestFoundSeq = nextBeam[0].seq;
        }
        if (bestFoundMM == 0) break;

        if (nextBeam.size() > 14) nextBeam.resize(14);
        beam = std::move(nextBeam);
    }

    if (!bestFoundSeq.empty() && bestFoundMM <= 2 && bestFoundMM < curMismatch) {
        outSeq = std::move(bestFoundSeq);
        outMismatch = bestFoundMM;
        return true;
    }
    return false;
}

// Full-screen translucent drag selector overlay
struct SelectorState {
    bool dragging = false;
    bool done = false;
    bool cancelled = false;
    POINT start{};
    POINT curr{};
    RECT result{};
};

inline LRESULT CALLBACK SelectorWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    SelectorState* st = reinterpret_cast<SelectorState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
            return 0;
        }
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE && st) {
                st->cancelled = true;
                st->done = true;
                DestroyWindow(hwnd);
            }
            return 0;
        case WM_LBUTTONDOWN:
            if (st) {
                st->dragging = true;
                st->start.x = (short)LOWORD(lp);
                st->start.y = (short)HIWORD(lp);
                st->curr = st->start;
                SetCapture(hwnd);
                InvalidateRect(hwnd, nullptr, TRUE);
            }
            return 0;
        case WM_MOUSEMOVE:
            if (st && st->dragging) {
                st->curr.x = (short)LOWORD(lp);
                st->curr.y = (short)HIWORD(lp);
                InvalidateRect(hwnd, nullptr, TRUE);
            }
            return 0;
        case WM_LBUTTONUP:
            if (st && st->dragging) {
                st->dragging = false;
                ReleaseCapture();
                st->curr.x = (short)LOWORD(lp);
                st->curr.y = (short)HIWORD(lp);
                RECT r{
                    std::min(st->start.x, st->curr.x),
                    std::min(st->start.y, st->curr.y),
                    std::max(st->start.x, st->curr.x),
                    std::max(st->start.y, st->curr.y)
                };
                POINT origin{0, 0};
                ClientToScreen(hwnd, &origin);
                r.left += origin.x; r.right += origin.x;
                r.top += origin.y;  r.bottom += origin.y;
                if (r.right - r.left >= 80 && r.bottom - r.top >= 80) {
                    st->result = r;
                    st->done = true;
                } else {
                    st->cancelled = true;
                    st->done = true;
                }
                DestroyWindow(hwnd);
            }
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT cr; GetClientRect(hwnd, &cr);
            HBRUSH bg = CreateSolidBrush(RGB(12, 18, 28));
            FillRect(hdc, &cr, bg);
            DeleteObject(bg);

            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, RGB(240, 245, 255));
            HFONT f = CreateFontW(24, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                  DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                  CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
            HGDIOBJ oldF = SelectObject(hdc, f);
            RECT tr{0, 32, cr.right, 80};
            DrawTextW(hdc, L"8x8 Satranç Tahtasını Fareyle Sürükleyerek Seçin  (İptal: ESC)", -1, &tr, DT_CENTER | DT_SINGLELINE);
            SelectObject(hdc, oldF);
            DeleteObject(f);

            if (st && st->dragging) {
                RECT sel{
                    std::min(st->start.x, st->curr.x),
                    std::min(st->start.y, st->curr.y),
                    std::max(st->start.x, st->curr.x),
                    std::max(st->start.y, st->curr.y)
                };
                HPEN pen = CreatePen(PS_SOLID, 3, RGB(129, 201, 102));
                HGDIOBJ oldP = SelectObject(hdc, pen);
                HGDIOBJ oldB = SelectObject(hdc, GetStockObject(NULL_BRUSH));
                Rectangle(hdc, sel.left, sel.top, sel.right, sel.bottom);

                HPEN gpen = CreatePen(PS_DOT, 1, RGB(230, 245, 190));
                SelectObject(hdc, gpen);
                for (int i = 1; i < 8; ++i) {
                    int x = sel.left + (sel.right - sel.left) * i / 8;
                    int y = sel.top + (sel.bottom - sel.top) * i / 8;
                    MoveToEx(hdc, x, sel.top, nullptr); LineTo(hdc, x, sel.bottom);
                    MoveToEx(hdc, sel.left, y, nullptr); LineTo(hdc, sel.right, y);
                }
                SelectObject(hdc, oldB);
                SelectObject(hdc, oldP);
                DeleteObject(gpen);
                DeleteObject(pen);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_DESTROY:
            if (st) st->done = true;
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

inline bool selectBoardRegionInteractive(HWND parent, RECT& outRect) {
    (void)parent;
    static bool registered = false;
    const wchar_t* cls = L"ChessRegionSelectorCls";
    if (!registered) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = SelectorWndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = cls;
        wc.hCursor = LoadCursor(nullptr, IDC_CROSS);
        RegisterClassW(&wc);
        registered = true;
    }

    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);

    SelectorState st;
    HWND hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW,
        cls, L"Tahta Seç", WS_POPUP | WS_VISIBLE,
        vx, vy, vw, vh,
        nullptr, nullptr, GetModuleHandleW(nullptr), &st);
    if (!hwnd) return false;

    SetLayeredWindowAttributes(hwnd, 0, 110, LWA_ALPHA);
    SetForegroundWindow(hwnd);

    MSG msg;
    while (!st.done && GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (!st.cancelled) {
        outRect = st.result;
        return true;
    }
    return false;
}

} // namespace reader
