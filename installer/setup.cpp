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
#include <dwmapi.h>
#include <stdint.h>
#include <stdio.h>
#include <string>
#include <vector>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "dwmapi.lib")

static const int ID_EDIT_PATH    = 101;
static const int ID_BTN_BROWSE   = 102;
static const int ID_CHK_SC_RUST  = 103;
static const int ID_CHK_SC_CPP   = 104;
static const int ID_CHK_LAUNCH   = 105;
static const int ID_BTN_INSTALL  = 106;
static const int ID_BTN_CLOSE    = 107;
static const int ID_PROGRESS     = 108;
static const int ID_LBL_STATUS   = 109;

static const UINT WM_INSTALL_DONE = WM_USER + 10;
static const UINT WM_INSTALL_STAT = WM_USER + 11;

static const COLORREF CLR_BG     = RGB(15, 19, 26);   // #0F131A
static const COLORREF CLR_CARD   = RGB(22, 28, 38);   // #161C26
static const COLORREF CLR_INPUT  = RGB(30, 38, 51);   // #1E2633
static const COLORREF CLR_BORDER = RGB(43, 54, 72);   // #2B3648
static const COLORREF CLR_TEXT   = RGB(238, 242, 248);
static const COLORREF CLR_MUTED  = RGB(148, 163, 184);
static const COLORREF CLR_BLUE   = RGB(59, 130, 246); // #3B82F6
static const COLORREF CLR_GREEN  = RGB(16, 185, 129); // #10B981

static HBRUSH g_brBg = NULL;
static HBRUSH g_brCard = NULL;
static HBRUSH g_brInput = NULL;
static HFONT  g_fTitle = NULL;
static HFONT  g_fSub = NULL;
static HFONT  g_fBody = NULL;
static HFONT  g_fBtn = NULL;

static HWND g_hWnd = NULL;
static HWND g_hEditPath = NULL;
static HWND g_hChkScRust = NULL;
static HWND g_hChkScCpp = NULL;
static HWND g_hChkLaunch = NULL;
static HWND g_hBtnInstall = NULL;
static HWND g_hBtnBrowse = NULL;
static HWND g_hBtnClose = NULL;
static HWND g_hProgress = NULL;
static HWND g_hStatus = NULL;
static bool g_installing = false;
static bool g_installedOk = false;

static wchar_t g_statusBuf[512] = L"Kurulum klasörünü seçip \"Kur\" butonuna tıkla.";

struct InstallParams {
    std::wstring destDir;
    bool createScRust;
    bool createScCpp;
    bool launchAfter;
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

static void postStatus(const std::wstring& msg) {
    wcsncpy(g_statusBuf, msg.c_str(), 511);
    g_statusBuf[511] = 0;
    PostMessageW(g_hWnd, WM_INSTALL_STAT, 0, 0);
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

    std::vector<BYTE> buf(1024 * 1024); // 1 MB buffer
    uint64_t remaining = footer.size;
    bool ok = true;
    while (remaining > 0) {
        DWORD toRead = (remaining > buf.size()) ? (DWORD)buf.size() : (DWORD)remaining;
        DWORD r = 0, w = 0;
        if (!ReadFile(hIn, buf.data(), toRead, &r, NULL) || r == 0) { ok = false; break; }
        if (!WriteFile(hOut, buf.data(), r, &w, NULL) || w != r) { ok = false; break; }
        remaining -= r;
        int pct = (int)(10 + ((footer.size - remaining) * 40 / footer.size));
        SendMessageW(g_hProgress, PBM_SETPOS, pct, 0);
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

    SendMessageW(g_hProgress, PBM_SETPOS, 5, 0);
    postStatus(L"Hedef klasör hazırlanıyor...");
    if (!createDirectoryRecursive(p->destDir)) {
        postStatus(L"Hata: Hedef klasör oluşturulamadı. Farklı bir klasör seçin.");
        PostMessageW(g_hWnd, WM_INSTALL_DONE, 0, 0);
        delete p;
        CoUninitialize();
        return 1;
    }

    wchar_t tempDir[MAX_PATH] = {0};
    GetTempPathW(MAX_PATH, tempDir);
    std::wstring tempZip = std::wstring(tempDir) + L"wolim_coach_payload.zip";

    postStatus(L"Kurulum paketi çıkarılıyor (1/2)...");
    if (!extractPayloadFromSelf(tempZip)) {
        postStatus(L"Hata: Gömülü kurulum paketi okunamadı.");
        PostMessageW(g_hWnd, WM_INSTALL_DONE, 0, 0);
        delete p;
        CoUninitialize();
        return 1;
    }

    SendMessageW(g_hProgress, PBM_SETPOS, 55, 0);
    postStatus(L"Dosyalar kuruluyor (2/2 — Stockfish dahil)...");
    if (!runTarExtract(tempZip, p->destDir)) {
        DeleteFileW(tempZip.c_str());
        postStatus(L"Hata: Dosyalar açılamadı. Klasör iznini kontrol edin.");
        PostMessageW(g_hWnd, WM_INSTALL_DONE, 0, 0);
        delete p;
        CoUninitialize();
        return 1;
    }

    DeleteFileW(tempZip.c_str());
    SendMessageW(g_hProgress, PBM_SETPOS, 85, 0);

    wchar_t desktopDir[MAX_PATH] = {0};
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_DESKTOPDIRECTORY, NULL, 0, desktopDir))) {
        if (p->createScRust) {
            createShortcut(p->destDir + L"\\WolimCoach.exe",
                           std::wstring(desktopDir) + L"\\Wolim Coach.lnk",
                           p->destDir, L"Wolim Coach (Rust + Slint) - by Wolimz");
        }
        if (p->createScCpp) {
            createShortcut(p->destDir + L"\\ChessCoach.exe",
                           std::wstring(desktopDir) + L"\\Wolim Coach (C++).lnk",
                           p->destDir, L"Wolim Coach (C++ / Win32) - by Wolimz");
        }
    }

    SendMessageW(g_hProgress, PBM_SETPOS, 100, 0);
    postStatus(L"Kurulum başarıyla tamamlandı! Wolim Coach hazır.");

    if (p->launchAfter) {
        std::wstring exe = p->destDir + L"\\WolimCoach.exe";
        if (GetFileAttributesW(exe.c_str()) != INVALID_FILE_ATTRIBUTES) {
            ShellExecuteW(NULL, L"open", exe.c_str(), NULL, p->destDir.c_str(), SW_SHOWNORMAL);
        }
    }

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

static void drawRoundedButton(LPDRAWITEMSTRUCT dis, bool isPrimary, bool isHover) {
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    bool disabled = (dis->itemState & ODS_DISABLED) != 0;

    HBRUSH bgBrush = isPrimary ? g_brCard : g_brCard;
    FillRect(hdc, &rc, bgBrush);

    COLORREF fill = CLR_INPUT;
    if (disabled) fill = RGB(36, 44, 58);
    else if (isPrimary) fill = pressed ? RGB(37, 99, 235) : (isHover ? RGB(79, 146, 255) : CLR_BLUE);
    else fill = pressed ? RGB(43, 54, 72) : RGB(30, 38, 51);

    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, isPrimary ? fill : CLR_BORDER);
    HGDIOBJ oldB = SelectObject(hdc, br);
    HGDIOBJ oldP = SelectObject(hdc, pen);
    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 10, 10);
    SelectObject(hdc, oldB);
    SelectObject(hdc, oldP);
    DeleteObject(br);
    DeleteObject(pen);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, disabled ? CLR_MUTED : CLR_TEXT);
    SelectObject(hdc, g_fBtn);

    wchar_t text[128] = {0};
    GetWindowTextW(dis->hwndItem, text, 128);
    DrawTextW(hdc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        BOOL dark = TRUE;
        DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));

        g_brBg = CreateSolidBrush(CLR_BG);
        g_brCard = CreateSolidBrush(CLR_CARD);
        g_brInput = CreateSolidBrush(CLR_INPUT);

        g_fTitle = CreateFontW(28, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        g_fSub   = CreateFontW(14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        g_fBody  = CreateFontW(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        g_fBtn   = CreateFontW(15, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");

        std::wstring defDir = getDefaultInstallDir();
        g_hEditPath = CreateWindowExW(0, L"EDIT", defDir.c_str(),
            WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | WS_BORDER,
            40, 186, 370, 32, hwnd, (HMENU)(INT_PTR)ID_EDIT_PATH, NULL, NULL);
        SendMessageW(g_hEditPath, WM_SETFONT, (WPARAM)g_fBody, TRUE);

        g_hBtnBrowse = CreateWindowExW(0, L"BUTTON", L"Gözat...",
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            420, 186, 98, 32, hwnd, (HMENU)(INT_PTR)ID_BTN_BROWSE, NULL, NULL);

        g_hChkScRust = CreateWindowExW(0, L"BUTTON", L"Masaüstü kısayolu oluştur (Wolim Coach • Rust + Slint)",
            WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
            42, 238, 460, 24, hwnd, (HMENU)(INT_PTR)ID_CHK_SC_RUST, NULL, NULL);
        SendMessageW(g_hChkScRust, WM_SETFONT, (WPARAM)g_fBody, TRUE);
        SendMessageW(g_hChkScRust, BM_SETCHECK, BST_CHECKED, 0);

        g_hChkScCpp = CreateWindowExW(0, L"BUTTON", L"Masaüstü kısayolu oluştur (ChessCoach • C++ / Win32)",
            WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
            42, 268, 460, 24, hwnd, (HMENU)(INT_PTR)ID_CHK_SC_CPP, NULL, NULL);
        SendMessageW(g_hChkScCpp, WM_SETFONT, (WPARAM)g_fBody, TRUE);

        g_hChkLaunch = CreateWindowExW(0, L"BUTTON", L"Kurulum bitince Wolim Coach'u başlat",
            WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
            42, 298, 460, 24, hwnd, (HMENU)(INT_PTR)ID_CHK_LAUNCH, NULL, NULL);
        SendMessageW(g_hChkLaunch, WM_SETFONT, (WPARAM)g_fBody, TRUE);
        SendMessageW(g_hChkLaunch, BM_SETCHECK, BST_CHECKED, 0);

        g_hProgress = CreateWindowExW(0, PROGRESS_CLASSW, NULL,
            WS_CHILD | WS_VISIBLE | PBS_SMOOTH,
            40, 344, 478, 16, hwnd, (HMENU)(INT_PTR)ID_PROGRESS, NULL, NULL);
        SendMessageW(g_hProgress, PBM_SETRANGE, 0, MAKELPARAM(0, 100));
        SendMessageW(g_hProgress, PBM_SETBKCOLOR, 0, (LPARAM)CLR_INPUT);
        SendMessageW(g_hProgress, PBM_SETBARCOLOR, 0, (LPARAM)CLR_BLUE);

        g_hStatus = CreateWindowExW(0, L"STATIC", g_statusBuf,
            WS_CHILD | WS_VISIBLE,
            40, 368, 478, 22, hwnd, (HMENU)(INT_PTR)ID_LBL_STATUS, NULL, NULL);
        SendMessageW(g_hStatus, WM_SETFONT, (WPARAM)g_fSub, TRUE);

        g_hBtnClose = CreateWindowExW(0, L"BUTTON", L"Kapat",
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            280, 412, 110, 38, hwnd, (HMENU)(INT_PTR)ID_BTN_CLOSE, NULL, NULL);

        g_hBtnInstall = CreateWindowExW(0, L"BUTTON", L"Kurulumu Başlat",
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            400, 412, 140, 38, hwnd, (HMENU)(INT_PTR)ID_BTN_INSTALL, NULL, NULL);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        FillRect(hdc, &rc, g_brBg);

        // Card container
        HBRUSH oldBr = (HBRUSH)SelectObject(hdc, g_brCard);
        HPEN pen = CreatePen(PS_SOLID, 1, CLR_BORDER);
        HPEN oldPen = (HPEN)SelectObject(hdc, pen);
        RoundRect(hdc, 22, 128, rc.right - 22, 398, 16, 16);
        SelectObject(hdc, oldBr);
        SelectObject(hdc, oldPen);
        DeleteObject(pen);

        // Accent bar
        HBRUSH accent = CreateSolidBrush(CLR_BLUE);
        RECT ab = { 24, 28, 30, 82 };
        FillRect(hdc, &ab, accent);
        DeleteObject(accent);

        SetBkMode(hdc, TRANSPARENT);
        SelectObject(hdc, g_fTitle);
        SetTextColor(hdc, CLR_TEXT);
        RECT t1 = { 44, 24, rc.right - 24, 58 };
        DrawTextW(hdc, L"Wolim Coach Kurulumu", -1, &t1, DT_LEFT | DT_SINGLELINE);

        SelectObject(hdc, g_fSub);
        SetTextColor(hdc, CLR_MUTED);
        RECT t2 = { 44, 58, rc.right - 24, 84 };
        DrawTextW(hdc, L"by Wolimz  •  Dual-Engine Satranç Asistanı (Rust + Slint & C++ + Stockfish)", -1, &t2, DT_LEFT | DT_SINGLELINE);

        RECT t3 = { 24, 98, rc.right - 24, 122 };
        DrawTextW(hdc, L"Paket içeriği: WolimCoach.exe, ChessCoach.exe, engines\\stockfish ve update.bat", -1, &t3, DT_LEFT | DT_SINGLELINE);

        SelectObject(hdc, g_fBody);
        SetTextColor(hdc, CLR_TEXT);
        RECT lbl = { 40, 156, 300, 180 };
        DrawTextW(hdc, L"Kurulum Klasörü:", -1, &lbl, DT_LEFT | DT_SINGLELINE);

        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC hdc = (HDC)wParam;
        HWND ctrl = (HWND)lParam;
        SetBkColor(hdc, CLR_CARD);
        SetTextColor(hdc, (ctrl == g_hStatus && g_installedOk) ? CLR_GREEN :
                          (ctrl == g_hStatus ? CLR_MUTED : CLR_TEXT));
        return (LRESULT)g_brCard;
    }
    case WM_CTLCOLOREDIT: {
        HDC hdc = (HDC)wParam;
        SetBkColor(hdc, CLR_INPUT);
        SetTextColor(hdc, CLR_TEXT);
        return (LRESULT)g_brInput;
    }
    case WM_DRAWITEM: {
        LPDRAWITEMSTRUCT dis = (LPDRAWITEMSTRUCT)lParam;
        if (dis->CtlID == ID_BTN_INSTALL) {
            drawRoundedButton(dis, true, false);
            return TRUE;
        } else if (dis->CtlID == ID_BTN_BROWSE || dis->CtlID == ID_BTN_CLOSE) {
            drawRoundedButton(dis, false, false);
            return TRUE;
        }
        break;
    }
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (id == ID_BTN_BROWSE && !g_installing) {
            browseForFolder(hwnd);
        } else if (id == ID_BTN_CLOSE) {
            if (!g_installing) PostQuitMessage(0);
        } else if (id == ID_BTN_INSTALL && !g_installing) {
            if (g_installedOk) { PostQuitMessage(0); return 0; }
            wchar_t pathBuf[MAX_PATH] = {0};
            GetWindowTextW(g_hEditPath, pathBuf, MAX_PATH);
            std::wstring dest(pathBuf);
            while (!dest.empty() && (dest.back() == L' ' || dest.back() == L'\\' || dest.back() == L'/'))
                dest.pop_back();
            if (dest.size() < 3) {
                MessageBoxW(hwnd, L"Lütfen geçerli bir kurulum klasörü seçin.", L"Wolim Coach", MB_ICONWARNING);
                return 0;
            }
            g_installing = true;
            EnableWindow(g_hBtnInstall, FALSE);
            EnableWindow(g_hBtnBrowse, FALSE);
            EnableWindow(g_hEditPath, FALSE);
            EnableWindow(g_hBtnClose, FALSE);

            InstallParams* p = new InstallParams();
            p->destDir = dest;
            p->createScRust = (SendMessageW(g_hChkScRust, BM_GETCHECK, 0, 0) == BST_CHECKED);
            p->createScCpp  = (SendMessageW(g_hChkScCpp,  BM_GETCHECK, 0, 0) == BST_CHECKED);
            p->launchAfter  = (SendMessageW(g_hChkLaunch, BM_GETCHECK, 0, 0) == BST_CHECKED);

            CreateThread(NULL, 0, installThreadProc, p, 0, NULL);
        }
        return 0;
    }
    case WM_INSTALL_STAT:
        SetWindowTextW(g_hStatus, g_statusBuf);
        InvalidateRect(g_hStatus, NULL, TRUE);
        return 0;
    case WM_INSTALL_DONE: {
        g_installing = false;
        g_installedOk = (wParam == 1);
        SetWindowTextW(g_hStatus, g_statusBuf);
        InvalidateRect(g_hStatus, NULL, TRUE);
        EnableWindow(g_hBtnClose, TRUE);
        if (g_installedOk) {
            SendMessageW(g_hProgress, PBM_SETBARCOLOR, 0, (LPARAM)CLR_GREEN);
            SetWindowTextW(g_hBtnInstall, L"Bitir");
            EnableWindow(g_hBtnInstall, TRUE);
        } else {
            EnableWindow(g_hBtnInstall, TRUE);
            EnableWindow(g_hBtnBrowse, TRUE);
            EnableWindow(g_hEditPath, TRUE);
        }
        return 0;
    }
    case WM_DESTROY:
        if (g_brBg) DeleteObject(g_brBg);
        if (g_brCard) DeleteObject(g_brCard);
        if (g_brInput) DeleteObject(g_brInput);
        if (g_fTitle) DeleteObject(g_fTitle);
        if (g_fSub) DeleteObject(g_fSub);
        if (g_fBody) DeleteObject(g_fBody);
        if (g_fBtn) DeleteObject(g_fBtn);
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
    wc.lpszClassName = L"WolimCoachSetupWnd";
    RegisterClassExW(&wc);

    int W = 576, H = 504;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - W) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - H) / 2;

    g_hWnd = CreateWindowExW(0, wc.lpszClassName, L"Wolim Coach — Kurulum Sihirbazı",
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
