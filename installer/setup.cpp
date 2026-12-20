#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <objbase.h>
#include <stdint.h>
#include <stdio.h>
#include <string>
#include <vector>

// Control IDs
static const int ID_BTN_BACK     = 101;
static const int ID_BTN_NEXT     = 102;
static const int ID_BTN_CANCEL   = 103;
static const int ID_EDIT_PATH    = 104;
static const int ID_BTN_BROWSE   = 105;
static const int ID_CHK_DESKTOP  = 106;
static const int ID_CHK_LAUNCH   = 107;
static const int ID_PROGRESS     = 108;
static const int ID_LBL_STATUS   = 109;
static const int ID_LBL_PERCENT  = 110;

static const UINT WM_INSTALL_DONE = WM_USER + 10;
static const UINT WM_INSTALL_STAT = WM_USER + 11;

// Classic Windows Wizard Colors
static const COLORREF CLR_WHITE  = RGB(255, 255, 255);
static const COLORREF CLR_BG     = RGB(240, 240, 240);
static const COLORREF CLR_SIDE   = RGB(26, 62, 114);
static const COLORREF CLR_ACCENT = RGB(59, 130, 246);
static const COLORREF CLR_LINE   = RGB(200, 200, 200);
static const COLORREF CLR_TEXT   = RGB(24, 24, 24);
static const COLORREF CLR_MUTED  = RGB(96, 96, 96);

enum WizardPage {
    PAGE_WELCOME = 0,
    PAGE_PATH    = 1,
    PAGE_TASKS   = 2,
    PAGE_INSTALL = 3,
    PAGE_FINISH  = 4
};

static WizardPage g_page = PAGE_WELCOME;
static bool g_installing = false;
static bool g_installedOk = false;
static std::wstring g_destDir;
static bool g_createDesktop = true;
static bool g_launchAfter = true;
static wchar_t g_statusBuf[512] = L"Hazırlanıyor...";
static int g_percent = 0;

static HBRUSH g_brWhite = NULL;
static HBRUSH g_brBg = NULL;
static HFONT g_fWelcomeTitle = NULL;
static HFONT g_fHeaderTitle = NULL;
static HFONT g_fBody = NULL;
static HFONT g_fBold = NULL;

static HWND g_hWnd = NULL;
static HWND g_hBtnBack = NULL;
static HWND g_hBtnNext = NULL;
static HWND g_hBtnCancel = NULL;
static HWND g_hEditPath = NULL;
static HWND g_hBtnBrowse = NULL;
static HWND g_hChkDesktop = NULL;
static HWND g_hChkLaunch = NULL;
static HWND g_hProgress = NULL;
static HWND g_hStatus = NULL;
static HWND g_hPercent = NULL;

struct InstallParams {
    std::wstring destDir;
    bool createDesktop;
};

#pragma pack(push, 1)
struct PayloadFooter {
    char     magic[8]; // "WLMZIP01"
    uint64_t offset;
    uint64_t size;
};
#pragma pack(pop)

static std::wstring getDefaultInstallDir() {
    wchar_t localApp[MAX_PATH] = {0};
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp)) && localApp[0]) {
        return std::wstring(localApp) + L"\\WolimCoach";
    }
    return L"C:\\WolimCoach";
}

static void postStatus(const std::wstring& msg, int pct) {
    wcsncpy(g_statusBuf, msg.c_str(), 511);
    g_statusBuf[511] = 0;
    g_percent = pct;
    PostMessageW(g_hWnd, WM_INSTALL_STAT, (WPARAM)pct, 0);
}

static bool createDirectoryRecursive(const std::wstring& path) {
    if (path.empty()) return false;
    DWORD attr = GetFileAttributesW(path.c_str());
    if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY)) return true;
    int res = SHCreateDirectoryExW(NULL, path.c_str(), NULL);
    return (res == ERROR_SUCCESS || res == ERROR_FILE_EXISTS || res == ERROR_ALREADY_EXISTS);
}

static bool createShortcut(const std::wstring& targetPath, const std::wstring& shortcutPath,
                           const std::wstring& workDir, const std::wstring& desc) {
    IShellLinkW* psl = NULL;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER,
                                  IID_IShellLinkW, (void**)&psl);
    if (FAILED(hr) || !psl) return false;
    psl->SetPath(targetPath.c_str());
    psl->SetWorkingDirectory(workDir.c_str());
    psl->SetDescription(desc.c_str());
    IPersistFile* ppf = NULL;
    hr = psl->QueryInterface(IID_IPersistFile, (void**)&ppf);
    bool ok = false;
    if (SUCCEEDED(hr) && ppf) {
        ok = SUCCEEDED(ppf->Save(shortcutPath.c_str(), TRUE));
        ppf->Release();
    }
    psl->Release();
    return ok;
}

static bool extractPayloadFromSelf(const std::wstring& tempZipPath) {
    wchar_t selfPath[MAX_PATH] = {0};
    if (!GetModuleFileNameW(NULL, selfPath, MAX_PATH)) return false;

    HANDLE hIn = CreateFileW(selfPath, GENERIC_READ, FILE_SHARE_READ, NULL,
                             OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hIn == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER fileSize;
    if (!GetFileSizeEx(hIn, &fileSize) || fileSize.QuadPart < (LONGLONG)sizeof(PayloadFooter)) {
        CloseHandle(hIn);
        return false;
    }

    LARGE_INTEGER seekPos;
    seekPos.QuadPart = fileSize.QuadPart - (LONGLONG)sizeof(PayloadFooter);
    SetFilePointerEx(hIn, seekPos, NULL, FILE_BEGIN);

    PayloadFooter footer;
    DWORD bytesRead = 0;
    if (!ReadFile(hIn, &footer, sizeof(footer), &bytesRead, NULL) || bytesRead != sizeof(footer)) {
        CloseHandle(hIn);
        return false;
    }

    if (memcmp(footer.magic, "WLMZIP01", 8) != 0 || footer.size == 0 ||
        footer.offset + footer.size + sizeof(PayloadFooter) > (uint64_t)fileSize.QuadPart) {
        CloseHandle(hIn);
        return false;
    }

    HANDLE hOut = CreateFileW(tempZipPath.c_str(), GENERIC_WRITE, 0, NULL,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hOut == INVALID_HANDLE_VALUE) {
        CloseHandle(hIn);
        return false;
    }

    seekPos.QuadPart = (LONGLONG)footer.offset;
    SetFilePointerEx(hIn, seekPos, NULL, FILE_BEGIN);

    std::vector<BYTE> buf(1024 * 1024);
    uint64_t remaining = footer.size;
    bool ok = true;
    int lastPct = 10;
    while (remaining > 0) {
        DWORD toRead = (remaining > buf.size()) ? (DWORD)buf.size() : (DWORD)remaining;
        DWORD r = 0, w = 0;
        if (!ReadFile(hIn, buf.data(), toRead, &r, NULL) || r == 0) { ok = false; break; }
        if (!WriteFile(hOut, buf.data(), r, &w, NULL) || w != r) { ok = false; break; }
        remaining -= r;
        int pct = (int)(10 + ((footer.size - remaining) * 40 / footer.size));
        if (pct != lastPct) {
            lastPct = pct;
            postStatus(L"Kurulum paketi çıkarılıyor...", pct);
        }
    }

    CloseHandle(hOut);
    CloseHandle(hIn);
    if (!ok) DeleteFileW(tempZipPath.c_str());
    return ok;
}

static bool runTarExtract(const std::wstring& zipPath, const std::wstring& destDir) {
    std::wstring cmd = L"\"C:\\Windows\\System32\\tar.exe\" -xf \"" + zipPath + L"\" -C \"" + destDir + L"\"";
    std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back(0);

    STARTUPINFOW si = {0};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi = {0};

    if (!CreateProcessW(NULL, cmdBuf.data(), NULL, NULL, FALSE, CREATE_NO_WINDOW,
                        NULL, NULL, &si, &pi)) {
        return false;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return exitCode == 0;
}

static DWORD WINAPI installThreadProc(LPVOID param) {
    InstallParams* p = (InstallParams*)param;
    CoInitialize(NULL);

    postStatus(L"Hedef klasör oluşturuluyor...", 5);
    if (!createDirectoryRecursive(p->destDir)) {
        postStatus(L"Hata: Hedef klasör oluşturulamadı.", 0);
        PostMessageW(g_hWnd, WM_INSTALL_DONE, 0, 0);
        delete p;
        CoUninitialize();
        return 1;
    }

    wchar_t tempDir[MAX_PATH] = {0};
    GetTempPathW(MAX_PATH, tempDir);
    std::wstring tempZip = std::wstring(tempDir) + L"wolim_coach_payload.zip";

    postStatus(L"Kurulum paketi çıkarılıyor...", 10);
    if (!extractPayloadFromSelf(tempZip)) {
        postStatus(L"Hata: Gömülü kurulum paketi okunamadı.", 0);
        PostMessageW(g_hWnd, WM_INSTALL_DONE, 0, 0);
        delete p;
        CoUninitialize();
        return 1;
    }

    postStatus(L"ChessCoach.exe ve Stockfish dosyaları kuruluyor...", 60);
    if (!runTarExtract(tempZip, p->destDir)) {
        DeleteFileW(tempZip.c_str());
        postStatus(L"Hata: Dosyalar çıkarılamadı. Klasör iznini kontrol edin.", 0);
        PostMessageW(g_hWnd, WM_INSTALL_DONE, 0, 0);
        delete p;
        CoUninitialize();
        return 1;
    }

    DeleteFileW(tempZip.c_str());
    postStatus(L"Kısayollar oluşturuluyor...", 88);

    if (p->createDesktop) {
        wchar_t desktopDir[MAX_PATH] = {0};
        if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_DESKTOPDIRECTORY, NULL, 0, desktopDir))) {
            createShortcut(p->destDir + L"\\ChessCoach.exe",
                           std::wstring(desktopDir) + L"\\Wolim Coach.lnk",
                           p->destDir, L"Wolim Coach - by Wolimz");
        }
    }

    postStatus(L"Tamamlandı.", 100);
    PostMessageW(g_hWnd, WM_INSTALL_DONE, 1, 0);
    delete p;
    CoUninitialize();
    return 0;
}

static void browseForFolder(HWND hwnd) {
    BROWSEINFOW bi = {0};
    bi.hwndOwner = hwnd;
    bi.lpszTitle = L"Wolim Coach'un kurulacağı klasörü seçin:";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_EDITBOX;
    LPITEMIDLIST pidl = SHBrowseForFolderW(&bi);
    if (pidl) {
        wchar_t path[MAX_PATH] = {0};
        if (SHGetPathFromIDListW(pidl, path)) {
            std::wstring p(path);
            if (p.size() > 3 && p.back() != L'\\' &&
                p.find(L"WolimCoach") == std::wstring::npos) {
                p += L"\\WolimCoach";
            }
            SetWindowTextW(g_hEditPath, p.c_str());
        }
        CoTaskMemFree(pidl);
    }
}

static void updatePageUI() {
    bool isWelcome = (g_page == PAGE_WELCOME);
    bool isPath    = (g_page == PAGE_PATH);
    bool isTasks   = (g_page == PAGE_TASKS);
    bool isInstall = (g_page == PAGE_INSTALL);
    bool isFinish  = (g_page == PAGE_FINISH);

    ShowWindow(g_hEditPath,   isPath ? SW_SHOW : SW_HIDE);
    ShowWindow(g_hBtnBrowse,  isPath ? SW_SHOW : SW_HIDE);
    ShowWindow(g_hChkDesktop, isTasks ? SW_SHOW : SW_HIDE);
    ShowWindow(g_hChkLaunch,  isFinish ? SW_SHOW : SW_HIDE);
    ShowWindow(g_hProgress,   isInstall ? SW_SHOW : SW_HIDE);
    ShowWindow(g_hStatus,     isInstall ? SW_SHOW : SW_HIDE);
    ShowWindow(g_hPercent,    isInstall ? SW_SHOW : SW_HIDE);

    if (isWelcome) {
        EnableWindow(g_hBtnBack, FALSE);
        SetWindowTextW(g_hBtnNext, L"İleri >");
        EnableWindow(g_hBtnNext, TRUE);
        EnableWindow(g_hBtnCancel, TRUE);
    } else if (isPath) {
        EnableWindow(g_hBtnBack, TRUE);
        SetWindowTextW(g_hBtnNext, L"İleri >");
        EnableWindow(g_hBtnNext, TRUE);
        EnableWindow(g_hBtnCancel, TRUE);
    } else if (isTasks) {
        EnableWindow(g_hBtnBack, TRUE);
        SetWindowTextW(g_hBtnNext, L"Kur");
        EnableWindow(g_hBtnNext, TRUE);
        EnableWindow(g_hBtnCancel, TRUE);
    } else if (isInstall) {
        EnableWindow(g_hBtnBack, FALSE);
        SetWindowTextW(g_hBtnNext, L"Kur");
        EnableWindow(g_hBtnNext, FALSE);
        EnableWindow(g_hBtnCancel, FALSE);
    } else if (isFinish) {
        EnableWindow(g_hBtnBack, FALSE);
        SetWindowTextW(g_hBtnNext, L"Son");
        EnableWindow(g_hBtnNext, TRUE);
        EnableWindow(g_hBtnCancel, FALSE);
    }

    InvalidateRect(g_hWnd, NULL, TRUE);
}

static void drawLine(HDC hdc, int x1, int y1, int x2, int y2, COLORREF clr) {
    HPEN p = CreatePen(PS_SOLID, 1, clr);
    HGDIOBJ old = SelectObject(hdc, p);
    MoveToEx(hdc, x1, y1, NULL);
    LineTo(hdc, x2, y2);
    SelectObject(hdc, old);
    DeleteObject(p);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        g_brWhite = CreateSolidBrush(CLR_WHITE);
        g_brBg    = CreateSolidBrush(CLR_BG);

        g_fWelcomeTitle = CreateFontW(22, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        g_fHeaderTitle = CreateFontW(16, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        g_fBody = CreateFontW(14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        g_fBold = CreateFontW(14, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");

        g_destDir = getDefaultInstallDir();

        // Destination Path page controls
        g_hEditPath = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", g_destDir.c_str(),
            WS_CHILD | ES_AUTOHSCROLL,
            26, 152, 344, 24, hwnd, (HMENU)(INT_PTR)ID_EDIT_PATH, NULL, NULL);
        SendMessageW(g_hEditPath, WM_SETFONT, (WPARAM)g_fBody, TRUE);

        g_hBtnBrowse = CreateWindowExW(0, L"BUTTON", L"Gözat...",
            WS_CHILD | BS_PUSHBUTTON,
            378, 150, 92, 27, hwnd, (HMENU)(INT_PTR)ID_BTN_BROWSE, NULL, NULL);
        SendMessageW(g_hBtnBrowse, WM_SETFONT, (WPARAM)g_fBody, TRUE);

        // Tasks page controls
        g_hChkDesktop = CreateWindowExW(0, L"BUTTON", L"Masaüstü kısayolu oluştur (Wolim Coach)",
            WS_CHILD | BS_AUTOCHECKBOX,
            32, 138, 380, 22, hwnd, (HMENU)(INT_PTR)ID_CHK_DESKTOP, NULL, NULL);
        SendMessageW(g_hChkDesktop, WM_SETFONT, (WPARAM)g_fBody, TRUE);
        SendMessageW(g_hChkDesktop, BM_SETCHECK, BST_CHECKED, 0);

        // Install page controls
        g_hStatus = CreateWindowExW(0, L"STATIC", g_statusBuf,
            WS_CHILD,
            26, 108, 380, 20, hwnd, (HMENU)(INT_PTR)ID_LBL_STATUS, NULL, NULL);
        SendMessageW(g_hStatus, WM_SETFONT, (WPARAM)g_fBody, TRUE);

        g_hPercent = CreateWindowExW(0, L"STATIC", L"0%",
            WS_CHILD | SS_RIGHT,
            410, 108, 60, 20, hwnd, (HMENU)(INT_PTR)ID_LBL_PERCENT, NULL, NULL);
        SendMessageW(g_hPercent, WM_SETFONT, (WPARAM)g_fBold, TRUE);

        g_hProgress = CreateWindowExW(0, PROGRESS_CLASSW, NULL,
            WS_CHILD | PBS_SMOOTH,
            26, 134, 444, 22, hwnd, (HMENU)(INT_PTR)ID_PROGRESS, NULL, NULL);
        SendMessageW(g_hProgress, PBM_SETRANGE, 0, MAKELPARAM(0, 100));

        // Finish page controls
        g_hChkLaunch = CreateWindowExW(0, L"BUTTON", L"Wolim Coach'u şimdi başlat",
            WS_CHILD | BS_AUTOCHECKBOX,
            188, 178, 280, 22, hwnd, (HMENU)(INT_PTR)ID_CHK_LAUNCH, NULL, NULL);
        SendMessageW(g_hChkLaunch, WM_SETFONT, (WPARAM)g_fBody, TRUE);
        SendMessageW(g_hChkLaunch, BM_SETCHECK, BST_CHECKED, 0);

        // Classic bottom navigation buttons
        g_hBtnBack = CreateWindowExW(0, L"BUTTON", L"< Geri",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            204, 326, 86, 26, hwnd, (HMENU)(INT_PTR)ID_BTN_BACK, NULL, NULL);
        SendMessageW(g_hBtnBack, WM_SETFONT, (WPARAM)g_fBody, TRUE);

        g_hBtnNext = CreateWindowExW(0, L"BUTTON", L"İleri >",
            WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
            296, 326, 86, 26, hwnd, (HMENU)(INT_PTR)ID_BTN_NEXT, NULL, NULL);
        SendMessageW(g_hBtnNext, WM_SETFONT, (WPARAM)g_fBody, TRUE);

        g_hBtnCancel = CreateWindowExW(0, L"BUTTON", L"İptal",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            394, 326, 82, 26, hwnd, (HMENU)(INT_PTR)ID_BTN_CANCEL, NULL, NULL);
        SendMessageW(g_hBtnCancel, WM_SETFONT, (WPARAM)g_fBody, TRUE);

        updatePageUI();
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);

        if (g_page == PAGE_WELCOME || g_page == PAGE_FINISH) {
            // White full panel + left classic sidebar banner
            FillRect(hdc, &rc, g_brWhite);
            RECT side = { 0, 0, 164, 314 };
            HBRUSH brSide = CreateSolidBrush(CLR_SIDE);
            FillRect(hdc, &side, brSide);
            DeleteObject(brSide);

            RECT stripe = { 160, 0, 164, 314 };
            HBRUSH brAcc = CreateSolidBrush(CLR_ACCENT);
            FillRect(hdc, &stripe, brAcc);
            DeleteObject(brAcc);

            // Sidebar text
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, CLR_WHITE);
            SelectObject(hdc, g_fHeaderTitle);
            RECT st1 = { 18, 28, 152, 56 };
            DrawTextW(hdc, L"WOLIM COACH", -1, &st1, DT_LEFT | DT_SINGLELINE);
            SelectObject(hdc, g_fBody);
            SetTextColor(hdc, RGB(191, 219, 254));
            RECT st2 = { 18, 52, 152, 74 };
            DrawTextW(hdc, L"by Wolimz", -1, &st2, DT_LEFT | DT_SINGLELINE);
            RECT st3 = { 18, 256, 152, 296 };
            DrawTextW(hdc, L"Dual-Engine\nChessCoach.exe\nStockfish UCI", -1, &st3, DT_LEFT);

            // Right content area
            SetTextColor(hdc, CLR_TEXT);
            if (g_page == PAGE_WELCOME) {
                SelectObject(hdc, g_fWelcomeTitle);
                RECT t1 = { 188, 24, rc.right - 22, 86 };
                DrawTextW(hdc, L"Wolim Coach Kurulum\nSihirbazına Hoş Geldiniz", -1, &t1, DT_LEFT | DT_WORDBREAK);

                SelectObject(hdc, g_fBody);
                RECT t2 = { 188, 100, rc.right - 22, 210 };
                DrawTextW(hdc,
                    L"Bu sihirbaz bilgisayarınıza Wolim Coach (ChessCoach.exe) "
                    L"uygulamasını ve gerekli Stockfish motorunu kuracaktır.\n\n"
                    L"Devam etmek için İleri'ye tıklayın.",
                    -1, &t2, DT_LEFT | DT_WORDBREAK);

                SetTextColor(hdc, CLR_MUTED);
                RECT t3 = { 188, 266, rc.right - 22, 294 };
                DrawTextW(hdc, L"İçerik: ChessCoach.exe, engines\\stockfish, update.bat", -1, &t3, DT_LEFT | DT_WORDBREAK);
            } else {
                SelectObject(hdc, g_fWelcomeTitle);
                RECT t1 = { 188, 24, rc.right - 22, 86 };
                DrawTextW(hdc, L"Wolim Coach Kurulumu\nTamamlandı", -1, &t1, DT_LEFT | DT_WORDBREAK);

                SelectObject(hdc, g_fBody);
                std::wstring doneMsg =
                    L"Wolim Coach bilgisayarınıza başarıyla kuruldu.\n\n"
                    L"Konum: " + g_destDir + L"\n\n"
                    L"Sihirbazı kapatmak için Son'a tıklayın.";
                RECT t2 = { 188, 100, rc.right - 22, 174 };
                DrawTextW(hdc, doneMsg.c_str(), -1, &t2, DT_LEFT | DT_WORDBREAK);
            }
        } else {
            // Classic gray body + white top banner
            FillRect(hdc, &rc, g_brBg);
            RECT hdr = { 0, 0, rc.right, 64 };
            FillRect(hdc, &hdr, g_brWhite);
            drawLine(hdc, 0, 64, rc.right, 64, CLR_LINE);

            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, CLR_TEXT);
            SelectObject(hdc, g_fHeaderTitle);
            RECT hTitle = { 22, 12, rc.right - 22, 34 };
            SelectObject(hdc, g_fBody);
            RECT hSub = { 22, 35, rc.right - 22, 56 };

            if (g_page == PAGE_PATH) {
                SelectObject(hdc, g_fHeaderTitle);
                DrawTextW(hdc, L"Kurulum Konumunu Seçin", -1, &hTitle, DT_LEFT | DT_SINGLELINE);
                SelectObject(hdc, g_fBody);
                SetTextColor(hdc, CLR_MUTED);
                DrawTextW(hdc, L"Wolim Coach nereye kurulsun?", -1, &hSub, DT_LEFT | DT_SINGLELINE);

                SetTextColor(hdc, CLR_TEXT);
                RECT d1 = { 26, 86, rc.right - 26, 134 };
                DrawTextW(hdc,
                    L"Kurulum programı Wolim Coach'u aşağıdaki klasöre kuracaktır. "
                    L"Farklı bir klasör seçmek için Gözat'a tıklayın.",
                    -1, &d1, DT_LEFT | DT_WORDBREAK);

                SetTextColor(hdc, CLR_MUTED);
                RECT d2 = { 26, 268, rc.right - 26, 290 };
                DrawTextW(hdc, L"Gerekli disk alanı: yaklaşık 106 MB", -1, &d2, DT_LEFT | DT_SINGLELINE);
            } else if (g_page == PAGE_TASKS) {
                SelectObject(hdc, g_fHeaderTitle);
                DrawTextW(hdc, L"Ek Görevleri Seçin", -1, &hTitle, DT_LEFT | DT_SINGLELINE);
                SelectObject(hdc, g_fBody);
                SetTextColor(hdc, CLR_MUTED);
                DrawTextW(hdc, L"Hangi ek görevler gerçekleştirilsin?", -1, &hSub, DT_LEFT | DT_SINGLELINE);

                SetTextColor(hdc, CLR_TEXT);
                RECT d1 = { 26, 86, rc.right - 26, 124 };
                DrawTextW(hdc,
                    L"Kurulum sırasında yapılmasını istediğiniz ek görevleri seçip Kur'a tıklayın:",
                    -1, &d1, DT_LEFT | DT_WORDBREAK);

                SetTextColor(hdc, CLR_MUTED);
                std::wstring sum = L"Hedef klasör:\n" + g_destDir;
                RECT d2 = { 26, 200, rc.right - 26, 246 };
                DrawTextW(hdc, sum.c_str(), -1, &d2, DT_LEFT | DT_WORDBREAK);
            } else if (g_page == PAGE_INSTALL) {
                SelectObject(hdc, g_fHeaderTitle);
                DrawTextW(hdc, L"Kuruluyor", -1, &hTitle, DT_LEFT | DT_SINGLELINE);
                SelectObject(hdc, g_fBody);
                SetTextColor(hdc, CLR_MUTED);
                DrawTextW(hdc, L"Lütfen Wolim Coach bilgisayarınıza kurulurken bekleyin.", -1, &hSub, DT_LEFT | DT_SINGLELINE);
            }
        }

        // Bottom button bar
        RECT foot = { 0, 314, rc.right, rc.bottom };
        FillRect(hdc, &foot, g_brBg);
        drawLine(hdc, 0, 314, rc.right, 314, CLR_LINE);

        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC hdc = (HDC)wParam;
        SetBkColor(hdc, CLR_BG);
        SetTextColor(hdc, CLR_TEXT);
        return (LRESULT)g_brBg;
    }
    case WM_CTLCOLORBTN: {
        HDC hdc = (HDC)wParam;
        HWND ctrl = (HWND)lParam;
        if (ctrl == g_hChkLaunch) {
            SetBkColor(hdc, CLR_WHITE);
            SetTextColor(hdc, CLR_TEXT);
            return (LRESULT)g_brWhite;
        }
        SetBkColor(hdc, CLR_BG);
        SetTextColor(hdc, CLR_TEXT);
        return (LRESULT)g_brBg;
    }
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (id == ID_BTN_BROWSE) {
            browseForFolder(hwnd);
        } else if (id == ID_BTN_CANCEL) {
            if (!g_installing) {
                if (MessageBoxW(hwnd, L"Kurulumdan çıkmak istediğinize emin misiniz?",
                                L"Wolim Coach Kurulumu", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                    PostQuitMessage(0);
                }
            }
        } else if (id == ID_BTN_BACK && !g_installing) {
            if (g_page == PAGE_PATH) g_page = PAGE_WELCOME;
            else if (g_page == PAGE_TASKS) g_page = PAGE_PATH;
            updatePageUI();
        } else if (id == ID_BTN_NEXT && !g_installing) {
            if (g_page == PAGE_WELCOME) {
                g_page = PAGE_PATH;
                updatePageUI();
            } else if (g_page == PAGE_PATH) {
                wchar_t buf[MAX_PATH] = {0};
                GetWindowTextW(g_hEditPath, buf, MAX_PATH);
                std::wstring dest(buf);
                while (!dest.empty() && (dest.back() == L' ' || dest.back() == L'\\' || dest.back() == L'/'))
                    dest.pop_back();
                if (dest.size() < 3) {
                    MessageBoxW(hwnd, L"Lütfen geçerli bir kurulum klasörü seçin.",
                                L"Wolim Coach Kurulumu", MB_ICONWARNING);
                    return 0;
                }
                g_destDir = dest;
                g_page = PAGE_TASKS;
                updatePageUI();
            } else if (g_page == PAGE_TASKS) {
                g_createDesktop = (SendMessageW(g_hChkDesktop, BM_GETCHECK, 0, 0) == BST_CHECKED);
                g_page = PAGE_INSTALL;
                g_installing = true;
                updatePageUI();

                InstallParams* p = new InstallParams();
                p->destDir = g_destDir;
                p->createDesktop = g_createDesktop;
                CreateThread(NULL, 0, installThreadProc, p, 0, NULL);
            } else if (g_page == PAGE_FINISH) {
                g_launchAfter = (SendMessageW(g_hChkLaunch, BM_GETCHECK, 0, 0) == BST_CHECKED);
                if (g_launchAfter) {
                    std::wstring exe = g_destDir + L"\\ChessCoach.exe";
                    if (GetFileAttributesW(exe.c_str()) != INVALID_FILE_ATTRIBUTES) {
                        ShellExecuteW(NULL, L"open", exe.c_str(), NULL, g_destDir.c_str(), SW_SHOWNORMAL);
                    }
                }
                PostQuitMessage(0);
            }
        }
        return 0;
    }
    case WM_INSTALL_STAT: {
        SetWindowTextW(g_hStatus, g_statusBuf);
        SendMessageW(g_hProgress, PBM_SETPOS, (WPARAM)wParam, 0);
        wchar_t pbuf[16];
        swprintf(pbuf, 16, L"%d%%", (int)wParam);
        SetWindowTextW(g_hPercent, pbuf);
        return 0;
    }
    case WM_INSTALL_DONE: {
        g_installing = false;
        g_installedOk = (wParam == 1);
        if (g_installedOk) {
            g_page = PAGE_FINISH;
            updatePageUI();
        } else {
            MessageBoxW(hwnd, g_statusBuf, L"Kurulum Hatası", MB_ICONERROR);
            g_page = PAGE_PATH;
            updatePageUI();
        }
        return 0;
    }
    case WM_CLOSE:
        if (!g_installing) PostQuitMessage(0);
        return 0;
    case WM_DESTROY:
        if (g_brWhite) DeleteObject(g_brWhite);
        if (g_brBg) DeleteObject(g_brBg);
        if (g_fWelcomeTitle) DeleteObject(g_fWelcomeTitle);
        if (g_fHeaderTitle) DeleteObject(g_fHeaderTitle);
        if (g_fBody) DeleteObject(g_fBody);
        if (g_fBold) DeleteObject(g_fBold);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int nCmdShow) {
    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

    WNDCLASSEXW wc = { sizeof(wc) };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(CLR_BG);
    wc.lpszClassName = L"WolimCoachClassicSetup";
    RegisterClassExW(&wc);

    int W = 508, H = 402;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - W) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - H) / 2;

    g_hWnd = CreateWindowExW(0, wc.lpszClassName, L"Wolim Coach Kurulumu",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        sx, sy, W, H, NULL, NULL, hInst, NULL);
    ShowWindow(g_hWnd, nCmdShow);
    UpdateWindow(g_hWnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}
