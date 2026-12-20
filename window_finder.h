#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <vector>
#include <string>
#include <cmath>
#include <algorithm>
#include <cstdint>

namespace winfind {

struct WindowInfo {
    HWND hwnd = nullptr;
    std::wstring title;
    RECT rect{};
};

inline bool isLikelyBrowser(const std::wstring& title) {
    auto containsI = [&](const wchar_t* sub) {
        std::wstring a = title, b = sub;
        std::transform(a.begin(), a.end(), a.begin(), ::towlower);
        std::transform(b.begin(), b.end(), b.begin(), ::towlower);
        return a.find(b) != std::wstring::npos;
    };
    return containsI(L"chess") || containsI(L"chrome") || containsI(L"edge") ||
           containsI(L"brave") || containsI(L"firefox") || containsI(L"opera") ||
           containsI(L"vivaldi") || containsI(L"lichess");
}

inline std::vector<WindowInfo> enumerateVisibleWindows(HWND excludeHwnd) {
    struct EnumCtx {
        HWND exclude;
        std::vector<WindowInfo> list;
    } ctx{ excludeHwnd, {} };

    EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
        auto* c = reinterpret_cast<EnumCtx*>(lp);
        if (hwnd == c->exclude) return TRUE;
        if (!IsWindowVisible(hwnd) || IsIconic(hwnd)) return TRUE;

        int len = GetWindowTextLengthW(hwnd);
        if (len <= 0) return TRUE;
        std::wstring title(len + 1, L'\0');
        GetWindowTextW(hwnd, &title[0], len + 1);
        title.resize(len);

        // Skip empty / system shell windows
        if (title == L"Program Manager" || title == L"Windows Input Experience" ||
            title == L"Settings" || title == L"Microsoft Text Input Application")
            return TRUE;

        RECT r{};
        if (!GetWindowRect(hwnd, &r)) return TRUE;
        int w = r.right - r.left;
        int h = r.bottom - r.top;
        if (w < 320 || h < 320) return TRUE;

        LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        if ((ex & WS_EX_TOOLWINDOW) && !(ex & WS_EX_APPWINDOW)) return TRUE;

        c->list.push_back({hwnd, title, r});
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ctx));

    // Put chess/browser windows at the top
    std::stable_sort(ctx.list.begin(), ctx.list.end(), [](const WindowInfo& a, const WindowInfo& b) {
        return isLikelyBrowser(a.title) && !isLikelyBrowser(b.title);
    });
    return ctx.list;
}

// Fast automatic 8x8 chessboard detector inside any window rectangle.
// Uses alternating checkerboard edge-line correlation + corner luminance parity test.
inline bool autoDetectBoardInWindow(const RECT& winRect, RECT& outBoardRect, double& outScore) {
    outScore = 0.0;
    int ww = winRect.right - winRect.left;
    int wh = winRect.bottom - winRect.top;
    if (ww < 280 || wh < 280) return false;

    HDC hScreen = GetDC(nullptr);
    if (!hScreen) return false;
    HDC hMem = CreateCompatibleDC(hScreen);

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = ww;
    bmi.bmiHeader.biHeight = -wh; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP hBmp = CreateDIBSection(hScreen, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!hBmp || !bits) {
        if (hBmp) DeleteObject(hBmp);
        DeleteDC(hMem);
        ReleaseDC(nullptr, hScreen);
        return false;
    }

    HGDIOBJ oldObj = SelectObject(hMem, hBmp);
    BitBlt(hMem, 0, 0, ww, wh, hScreen, winRect.left, winRect.top, SRCCOPY);
    SelectObject(hMem, oldObj);

    const uint8_t* px = static_cast<const uint8_t*>(bits);
    auto getLum = [&](int x, int y) -> double {
        x = std::clamp(x, 0, ww - 1);
        y = std::clamp(y, 0, wh - 1);
        const uint8_t* p = px + (y * ww + x) * 4;
        return 0.299 * p[2] + 0.587 * p[1] + 0.114 * p[0];
    };

    // Downsample by factor of 2 for blazing speed (< 15ms even on 1920x1080)
    int ds = 2;
    int dw = ww / ds;
    int dh = wh / ds;
    std::vector<float> gray(dw * dh);
    for (int y = 0; y < dh; ++y) {
        for (int x = 0; x < dw; ++x) {
            gray[y * dw + x] = float(getLum(x * ds, y * ds));
        }
    }

    // Build alternating vertical edge map (edges that flip sign or are strong at square boundaries)
    std::vector<float> vEdge(dw, 0.0f);
    std::vector<float> hEdge(dh, 0.0f);

    // Limit scan to vertical range skipping browser tabs/address bar top ~10%
    int yMin = int(dh * 0.08);
    int yMax = dh - 2;
    for (int y = yMin; y < yMax; ++y) {
        for (int x = 1; x < dw - 1; ++x) {
            float g = std::abs(gray[y * dw + x + 1] - gray[y * dw + x - 1]);
            if (g > 18.0f && g < 160.0f) vEdge[x] += g;
        }
    }
    for (int y = yMin + 1; y < yMax; ++y) {
        for (int x = 1; x < dw - 1; ++x) {
            float g = std::abs(gray[(y + 1) * dw + x] - gray[(y - 1) * dw + x]);
            if (g > 18.0f && g < 160.0f) hEdge[y] += g;
        }
    }

    // Smooth edge profiles slightly (window of 3) to handle rounding
    auto smooth3 = [](const std::vector<float>& src) {
        std::vector<float> dst(src.size(), 0.0f);
        for (size_t i = 1; i + 1 < src.size(); ++i)
            dst[i] = src[i - 1] * 0.25f + src[i] * 0.5f + src[i + 1] * 0.25f;
        return dst;
    };
    vEdge = smooth3(vEdge);
    hEdge = smooth3(hEdge);

    // Find top candidate vertical & horizontal 8-square grids by correlation
    struct GridCand {
        int start;
        int size;
        float score;
    };

    int minBoard = std::max(140, std::min(dw, dh) / 4);
    int maxBoard = std::min(dw, dh) - 4;

    std::vector<GridCand> xCands, yCands;
    for (int size = minBoard; size <= maxBoard; size += 4) {
        float bestXS = 0.0f;
        int bestX = 0;
        for (int x0 = 0; x0 + size < dw; x0 += 4) {
            float s = 0.0f;
            for (int k = 0; k <= 8; ++k) {
                int pos = x0 + (size * k) / 8;
                s += vEdge[pos];
            }
            if (s > bestXS) { bestXS = s; bestX = x0; }
        }
        xCands.push_back({bestX, size, bestXS});
    }

    std::sort(xCands.begin(), xCands.end(), [](const GridCand& a, const GridCand& b) {
        return a.score > b.score;
    });
    if (xCands.size() > 12) xCands.resize(12);

    // Now test each candidate size & X against Y positions using TRUE checkerboard parity score!
    double bestParityScore = -1.0;
    RECT bestDS{};

    for (const auto& xc : xCands) {
        int sz = xc.size;
        int x0 = xc.start;
        float sq = float(sz) / 8.0f;

        // Find best Y0 for this exact square size `sz`
        std::vector<std::pair<float, int>> yTops;
        for (int y0 = 0; y0 + sz < dh; y0 += 4) {
            float s = 0.0f;
            for (int k = 0; k <= 8; ++k) {
                int pos = y0 + (sz * k) / 8;
                s += hEdge[pos];
            }
            yTops.push_back({s, y0});
        }
        std::sort(yTops.begin(), yTops.end(), [](const auto& a, const auto& b) {
            return a.first > b.first;
        });
        int testCount = std::min<int>(8, (int)yTops.size());

        for (int t = 0; t < testCount; ++t) {
            int y0 = yTops[t].second;

            // Sample clean corner luminance of all 64 cells & check alternating parity
            double evenSum = 0.0, oddSum = 0.0;
            int evenCnt = 0, oddCnt = 0;
            std::vector<double> evenVals, oddVals;
            evenVals.reserve(32);
            oddVals.reserve(32);

            for (int r = 0; r < 8; ++r) {
                for (int c = 0; c < 8; ++c) {
                    int px1 = std::clamp(int(x0 + c * sq + sq * 0.85f), 0, dw - 1);
                    int py1 = std::clamp(int(y0 + r * sq + sq * 0.14f), 0, dh - 1);
                    int px2 = std::clamp(int(x0 + c * sq + sq * 0.16f), 0, dw - 1);
                    int py2 = std::clamp(int(y0 + r * sq + sq * 0.14f), 0, dh - 1);
                    double l = 0.5 * (gray[py1 * dw + px1] + gray[py2 * dw + px2]);
                    if ((r + c) % 2 == 0) {
                        evenSum += l; evenCnt++; evenVals.push_back(l);
                    } else {
                        oddSum += l; oddCnt++; oddVals.push_back(l);
                    }
                }
            }
            if (evenCnt == 0 || oddCnt == 0) continue;
            double evenMean = evenSum / evenCnt;
            double oddMean = oddSum / oddCnt;
            double contrast = evenMean - oddMean; // Light square at (0,0) -> positive!
            if (contrast < 18.0) continue;

            // Count how many squares agree with the checkerboard light/dark parity
            double mid = 0.5 * (evenMean + oddMean);
            int agree = 0;
            for (double v : evenVals) if (v > mid) agree++;
            for (double v : oddVals)  if (v < mid) agree++;

            double parityRatio = double(agree) / 64.0;
            if (parityRatio < 0.78) continue;

            // Combined score favors high parity agreement + strong contrast + large clean board
            double score = parityRatio * parityRatio * contrast * std::sqrt(double(sz));
            if (score > bestParityScore) {
                bestParityScore = score;
                bestDS = { x0, y0, x0 + sz, y0 + sz };
            }
        }
    }

    DeleteObject(hBmp);
    DeleteDC(hMem);
    ReleaseDC(nullptr, hScreen);

    if (bestParityScore > 0.0) {
        // Convert back to virtual screen coordinates
        outBoardRect = {
            winRect.left + bestDS.left * ds,
            winRect.top + bestDS.top * ds,
            winRect.left + bestDS.right * ds,
            winRect.top + bestDS.bottom * ds
        };
        outScore = bestParityScore;
        return true;
    }
    return false;
}

} // namespace winfind
