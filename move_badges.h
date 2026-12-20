#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <gdiplus.h>
#include <cmath>
#include <string>
#include <vector>
#include <algorithm>
#include "chess_engine.h"
#include "openings.h"

namespace badges {

enum MoveClass : int {
    MB_NONE        = -1,
    MB_BRILLIANT   = 0,  // !!  (Teal)
    MB_GREAT       = 1,  // !   (Slate Blue)
    MB_INTERESTING = 2,  // !?  (Purple)
    MB_BOOK        = 3,  // Book (Tan/Brown)
    MB_BEST        = 4,  // Star (Bright Green)
    MB_EXCELLENT   = 5,  // Thumbs up (Green)
    MB_GOOD        = 6,  // Checkmark (Sage Green)
    MB_INACCURACY  = 7,  // ?!  (Amber Yellow)
    MB_MISTAKE     = 8,  // ?   (Orange)
    MB_MISS        = 9,  // X   (Coral Red)
    MB_BLUNDER     = 10, // ??  (Crimson Red)
    MB_COUNT       = 11
};

inline Gdiplus::Color badgeColor(MoveClass cls) {
    using Gdiplus::Color;
    switch (cls) {
        case MB_BRILLIANT:   return Color(255, 27, 172, 166);
        case MB_GREAT:       return Color(255, 92, 139, 176);
        case MB_INTERESTING: return Color(255, 130, 99, 219);
        case MB_BOOK:        return Color(255, 168, 136, 101);
        case MB_BEST:        return Color(255, 129, 182, 76);
        case MB_EXCELLENT:   return Color(255, 129, 182, 76);
        case MB_GOOD:        return Color(255, 121, 158, 98);
        case MB_INACCURACY:  return Color(255, 240, 193, 92);
        case MB_MISTAKE:     return Color(255, 230, 145, 44);
        case MB_MISS:        return Color(255, 238, 102, 102);
        case MB_BLUNDER:     return Color(255, 202, 52, 49);
        default:             return Color(0, 0, 0, 0);
    }
}

inline const wchar_t* badgeNameTR(MoveClass cls) {
    switch (cls) {
        case MB_BRILLIANT:   return L"Dahiçe (!!)";
        case MB_GREAT:       return L"Harika (!)";
        case MB_INTERESTING: return L"İlginç (!?)";
        case MB_BOOK:        return L"Kitap (Açılış)";
        case MB_BEST:        return L"En İyi (★)";
        case MB_EXCELLENT:   return L"Mükemmel (👍)";
        case MB_GOOD:        return L"İyi (✓)";
        case MB_INACCURACY:  return L"Küçük Hata (?!)";
        case MB_MISTAKE:     return L"Hata (?)";
        case MB_MISS:        return L"Kaçan Fırsat (×)";
        case MB_BLUNDER:     return L"Büyük Hata (\?\?)";
        default:             return L"";
    }
}

inline const wchar_t* badgeShortText(MoveClass cls) {
    switch (cls) {
        case MB_BRILLIANT:   return L"!!";
        case MB_GREAT:       return L"!";
        case MB_INTERESTING: return L"!?";
        case MB_BOOK:        return L"K";
        case MB_BEST:        return L"★";
        case MB_EXCELLENT:   return L"✓+";
        case MB_GOOD:        return L"✓";
        case MB_INACCURACY:  return L"?!";
        case MB_MISTAKE:     return L"?";
        case MB_MISS:        return L"×";
        case MB_BLUNDER:     return L"??";
        default:             return L"";
    }
}

inline const wchar_t* eloToTierLabel(int elo) {
    if (elo < 600)  return L"Yeni Başlayan";
    if (elo < 900)  return L"Acemi";
    if (elo < 1200) return L"Gelişen";
    if (elo < 1500) return L"Kulüp";
    if (elo < 1800) return L"Orta-İleri";
    if (elo < 2100) return L"İleri";
    if (elo < 2400) return L"Usta";
    return L"Büyükusta";
}

inline int eloToDepth(int elo) {
    if (elo < 700)  return 2;
    if (elo < 1200) return 3;
    if (elo < 1800) return 4;
    return 5;
}

inline bool isOnAnyWhiteOpening(const std::vector<std::string>& historyUCI, const std::vector<chess::Opening>& ops) {
    if (historyUCI.empty() || historyUCI.size() > 12) return false;
    for (const auto& op : ops) {
        if (historyUCI.size() <= op.movesUCI.size()) {
            bool match = true;
            for (size_t i = 0; i < historyUCI.size(); ++i) {
                if (historyUCI[i] != op.movesUCI[i]) { match = false; break; }
            }
            if (match) return true;
        }
    }
    return false;
}

// Classify a move right after it is played (using cpLoss from the mover's perspective)
inline MoveClass classifyMove(
    const chess::Board& beforeBoard,
    const chess::Move& m,
    const std::vector<chess::Engine::RankedMove>& rankedBefore,
    int playedCP,
    const std::vector<std::string>& historyAfterUCI,
    const std::vector<chess::Opening>& openings)
{
    if (isOnAnyWhiteOpening(historyAfterUCI, openings)) {
        return MB_BOOK;
    }

    int bestCP = rankedBefore.empty() ? playedCP : rankedBefore[0].scoreCP;
    int secondCP = rankedBefore.size() >= 2 ? rankedBefore[1].scoreCP : bestCP - 50;
    int cpLoss = std::max(0, bestCP - playedCP);

    bool isBest = (!rankedBefore.empty() && rankedBefore[0].move == m);

    // Check if move is a tactical sacrifice (moving a non-pawn to a square attacked by enemy)
    bool isSac = false;
    int pt = chess::pieceType(beforeBoard.sq[m.from]);
    if (pt >= 2 && pt <= 5) {
        chess::Board tmp = beforeBoard;
        chess::UndoState u;
        tmp.makeMove(m, u);
        if (tmp.isSquareAttacked(m.to, tmp.turn) && cpLoss <= 20) {
            // Confirm not just a trade of equal pawn
            if (!(m.flags & 1) || chess::pieceType(beforeBoard.sq[m.to]) < pt) {
                isSac = true;
            }
        }
    }

    bool givesCheck = false;
    {
        chess::Board tmp = beforeBoard;
        chess::UndoState u;
        tmp.makeMove(m, u);
        givesCheck = tmp.inCheck(tmp.turn);
    }

    if (isSac && cpLoss <= 18 && bestCP >= 40) return MB_BRILLIANT;
    if (isBest && (bestCP - secondCP) >= 120) return MB_GREAT;
    if (isBest || cpLoss <= 12) return MB_BEST;
    if (cpLoss <= 32) return MB_EXCELLENT;
    if (cpLoss <= 68) return MB_GOOD;
    if (cpLoss <= 100 && (givesCheck || (m.flags & 1))) return MB_INTERESTING;
    if (cpLoss <= 130) return MB_INACCURACY;
    if (bestCP >= 180 && playedCP <= 55) return MB_MISS;
    if (cpLoss <= 240) return MB_MISTAKE;
    return MB_BLUNDER;
}

// Draw crisp anti-aliased GDI+ move badge matching image_aefc26.png
inline void drawMoveBadge(Gdiplus::Graphics& gfx, MoveClass cls, float cx, float cy, float r) {
    using namespace Gdiplus;
    if (cls == MB_NONE) return;

    Color bg = badgeColor(cls);
    SolidBrush bgBrush(bg);
    SolidBrush whiteBrush(Color(255, 255, 255, 255));
    Pen ringPen(Color(235, 28, 30, 34), std::max(1.2f, r * 0.14f));

    gfx.FillEllipse(&bgBrush, cx - r, cy - r, r * 2.0f, r * 2.0f);
    gfx.DrawEllipse(&ringPen, cx - r, cy - r, r * 2.0f, r * 2.0f);

    Pen wPen(Color(255, 255, 255, 255), std::max(1.5f, r * 0.22f));
    wPen.SetStartCap(LineCapRound);
    wPen.SetEndCap(LineCapRound);
    wPen.SetLineJoin(LineJoinRound);

    if (cls == MB_BEST) {
        // 5-point star
        PointF pts[10];
        for (int i = 0; i < 10; ++i) {
            float ang = float(-3.14159265 / 2.0 + i * 3.14159265 / 5.0);
            float rr = (i % 2 == 0) ? (r * 0.62f) : (r * 0.28f);
            pts[i] = PointF(cx + std::cos(ang) * rr, cy + std::sin(ang) * rr);
        }
        gfx.FillPolygon(&whiteBrush, pts, 10);
    } else if (cls == MB_GOOD) {
        // Checkmark
        PointF pts[3] = {
            PointF(cx - r * 0.42f, cy + r * 0.04f),
            PointF(cx - r * 0.10f, cy + r * 0.34f),
            PointF(cx + r * 0.46f, cy - r * 0.32f)
        };
        gfx.DrawLines(&wPen, pts, 3);
    } else if (cls == MB_MISS) {
        // Crisp X
        float d = r * 0.36f;
        gfx.DrawLine(&wPen, cx - d, cy - d, cx + d, cy + d);
        gfx.DrawLine(&wPen, cx + d, cy - d, cx - d, cy + d);
    } else if (cls == MB_BOOK) {
        // Open book (two white pages)
        PointF leftP[4] = {
            PointF(cx - r * 0.52f, cy - r * 0.34f),
            PointF(cx - r * 0.06f, cy - r * 0.22f),
            PointF(cx - r * 0.06f, cy + r * 0.40f),
            PointF(cx - r * 0.52f, cy + r * 0.28f)
        };
        PointF rightP[4] = {
            PointF(cx + r * 0.52f, cy - r * 0.34f),
            PointF(cx + r * 0.06f, cy - r * 0.22f),
            PointF(cx + r * 0.06f, cy + r * 0.40f),
            PointF(cx + r * 0.52f, cy + r * 0.28f)
        };
        gfx.FillPolygon(&whiteBrush, leftP, 4);
        gfx.FillPolygon(&whiteBrush, rightP, 4);
    } else if (cls == MB_EXCELLENT) {
        // Simple clean thumbs-up silhouette
        gfx.FillRectangle(&whiteBrush, cx - r * 0.48f, cy - r * 0.06f, r * 0.24f, r * 0.50f);
        PointF hand[6] = {
            PointF(cx - r * 0.16f, cy + r * 0.42f),
            PointF(cx + r * 0.36f, cy + r * 0.42f),
            PointF(cx + r * 0.48f, cy + r * 0.00f),
            PointF(cx + r * 0.14f, cy - r * 0.06f),
            PointF(cx + r * 0.18f, cy - r * 0.46f),
            PointF(cx - r * 0.16f, cy - r * 0.04f)
        };
        gfx.FillPolygon(&whiteBrush, hand, 6);
    } else {
        // Text symbols: !!, !, !?, ?!, ?, ??
        const wchar_t* sym = badgeShortText(cls);
        FontFamily ff(L"Segoe UI");
        float fs = (wcslen(sym) >= 2) ? (r * 0.86f) : (r * 1.15f);
        Font f(&ff, fs, FontStyleBold, UnitPixel);
        StringFormat sf;
        sf.SetAlignment(StringAlignmentCenter);
        sf.SetLineAlignment(StringAlignmentCenter);
        RectF rc(cx - r, cy - r * 0.96f, r * 2.0f, r * 2.0f);
        gfx.DrawString(sym, -1, &f, rc, &sf, &whiteBrush);
    }
}

} // namespace badges
