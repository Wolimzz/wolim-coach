#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <string>
#include <vector>
#include <sstream>
#include <mutex>
#include <algorithm>
#include <cstdint>
#include "chess_engine.h"

namespace uci {

struct PVLine {
    int depth = 0;
    int scoreCP = 0;
    int scoreWhiteCP = 0;
    bool isMate = false;
    int mateIn = 0;
    std::string firstUCI;
    std::string firstSAN;
    std::string pvSAN;
    chess::Move firstMove;
};

struct AnalysisResult {
    bool fromStockfish = false;
    int depth = 0;
    uint64_t nodes = 0;
    uint64_t nps = 0;
    std::vector<PVLine> lines;
    std::vector<chess::Engine::RankedMove> ranked;
};

class StockfishClient {
public:
    bool available = false;
    std::wstring exePath;
    std::wstring engineName = L"Stockfish";
    std::mutex mtx;

    HANDLE hChildStdinWrite = nullptr;
    HANDLE hChildStdoutRead = nullptr;
    PROCESS_INFORMATION pi{};

    StockfishClient() = default;
    ~StockfishClient() { shutdown(); }

    static bool fileExistsW(const std::wstring& p) {
        if (p.empty()) return false;
        DWORD attr = GetFileAttributesW(p.c_str());
        return (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY));
    }

    static std::wstring findStockfishExecutable(const std::wstring& configPath) {
        // 1. Check config.ini override
        wchar_t cfgBuf[MAX_PATH]{};
        GetPrivateProfileStringW(L"Settings", L"StockfishPath", L"", cfgBuf, MAX_PATH, configPath.c_str());
        if (cfgBuf[0] && fileExistsW(cfgBuf)) return cfgBuf;

        // 2. Check next to ChessCoach.exe
        wchar_t modPath[MAX_PATH]{};
        GetModuleFileNameW(nullptr, modPath, MAX_PATH);
        std::wstring dir(modPath);
        size_t slash = dir.find_last_of(L"\\/");
        if (slash != std::wstring::npos) dir = dir.substr(0, slash);

        std::vector<std::wstring> candidates = {
            dir + L"\\engines\\stockfish.exe",
            dir + L"\\engines\\stockfish-windows-x86-64-universal.exe",
            dir + L"\\stockfish.exe",
            dir + L"\\stockfish-windows-x86-64-universal.exe",
            dir + L"\\stockfish\\stockfish-windows-x86-64-universal.exe"
        };
        for (const auto& c : candidates) {
            if (fileExistsW(c)) return c;
        }
        // Fallback: first stockfish*.exe inside engines folder
        WIN32_FIND_DATAW fd{};
        std::wstring pattern = dir + L"\\engines\\stockfish*.exe";
        HANDLE hf = FindFirstFileW(pattern.c_str(), &fd);
        if (hf != INVALID_HANDLE_VALUE) {
            std::wstring found = dir + L"\\engines\\" + fd.cFileName;
            FindClose(hf);
            if (fileExistsW(found)) return found;
        }
        return L"";
    }

    bool detectAndStart(const std::wstring& configPath = L"") {
        std::lock_guard<std::mutex> lk(mtx);
        if (available) return true;

        std::wstring sf = findStockfishExecutable(configPath);
        if (sf.empty()) {
            available = false;
            return false;
        }
        exePath = sf;
        std::wstring workDir = sf;
        size_t sl = workDir.find_last_of(L"\\/");
        if (sl != std::wstring::npos) workDir = workDir.substr(0, sl);

        SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
        HANDLE hOutRead = nullptr, hOutWrite = nullptr;
        HANDLE hInRead = nullptr, hInWrite = nullptr;
        if (!CreatePipe(&hOutRead, &hOutWrite, &sa, 0)) return false;
        SetHandleInformation(hOutRead, HANDLE_FLAG_INHERIT, 0);
        if (!CreatePipe(&hInRead, &hInWrite, &sa, 0)) {
            CloseHandle(hOutRead); CloseHandle(hOutWrite);
            return false;
        }
        SetHandleInformation(hInWrite, HANDLE_FLAG_INHERIT, 0);

        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        si.hStdOutput = hOutWrite;
        si.hStdError = hOutWrite;
        si.hStdInput = hInRead;

        std::wstring cmd = L"\"" + sf + L"\"";
        BOOL ok = CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, TRUE,
                                 CREATE_NO_WINDOW, nullptr, workDir.c_str(), &si, &pi);
        CloseHandle(hOutWrite);
        CloseHandle(hInRead);

        if (!ok) {
            CloseHandle(hOutRead);
            CloseHandle(hInWrite);
            return false;
        }

        hChildStdoutRead = hOutRead;
        hChildStdinWrite = hInWrite;

        sendLineLocked("uci");
        if (!waitForLocked("uciok", 4000)) {
            shutdownLocked();
            return false;
        }
        sendLineLocked("setoption name MultiPV value 3");
        sendLineLocked("setoption name Threads value 2");
        sendLineLocked("setoption name Hash value 64");
        sendLineLocked("isready");
        if (!waitForLocked("readyok", 4000)) {
            shutdownLocked();
            return false;
        }
        available = true;
        return true;
    }

    void shutdown() {
        std::lock_guard<std::mutex> lk(mtx);
        shutdownLocked();
    }

    bool analyzeFull(const chess::Board& b, int targetElo, int movetimeMs, AnalysisResult& out) {
        std::lock_guard<std::mutex> lk(mtx);
        if (!available) return false;
        out = AnalysisResult{};
        out.fromStockfish = true;

        int clampedElo = std::clamp(targetElo, 1320, 3190);
        if (targetElo < 3050) {
            sendLineLocked("setoption name UCI_LimitStrength value true");
            sendLineLocked("setoption name UCI_Elo value " + std::to_string(clampedElo));
        } else {
            sendLineLocked("setoption name UCI_LimitStrength value false");
        }

        std::string fen = b.toFEN();
        sendLineLocked("position fen " + fen);
        sendLineLocked("go movetime " + std::to_string(std::clamp(movetimeMs, 150, 2000)));

        struct RawPV {
            int depth = 0;
            int scoreCP = 0;
            bool isMate = false;
            int mateIn = 0;
            std::vector<std::string> pvUCI;
        };
        RawPV pvs[4];

        std::string buf;
        DWORD startTick = GetTickCount();
        while (GetTickCount() - startTick < DWORD(movetimeMs + 3000)) {
            std::string line;
            if (!readLineLocked(line, buf, 200)) continue;
            if (line.rfind("info ", 0) == 0 && line.find(" pv ") != std::string::npos) {
                std::istringstream iss(line);
                std::string tok;
                int depth = 0, mpv = 1, cp = 0, mateVal = 0;
                uint64_t nodes = 0, nps = 0;
                bool hasScore = false, isMate = false;
                std::vector<std::string> pv;
                while (iss >> tok) {
                    if (tok == "depth") iss >> depth;
                    else if (tok == "nodes") iss >> nodes;
                    else if (tok == "nps") iss >> nps;
                    else if (tok == "multipv") iss >> mpv;
                    else if (tok == "score") {
                        std::string type;
                        int val = 0;
                        iss >> type >> val;
                        if (type == "cp") { cp = val; hasScore = true; isMate = false; }
                        else if (type == "mate") {
                            isMate = true;
                            mateVal = val;
                            cp = (val > 0) ? (49000 - val * 10) : (-49000 - val * 10);
                            hasScore = true;
                        }
                    } else if (tok == "pv") {
                        std::string mv;
                        while (iss >> mv) pv.push_back(mv);
                        break;
                    }
                }
                if (nodes > out.nodes) out.nodes = nodes;
                if (nps > out.nps) out.nps = nps;
                if (hasScore && !pv.empty() && mpv >= 1 && mpv <= 3) {
                    if (depth >= pvs[mpv].depth) {
                        pvs[mpv].depth = depth;
                        pvs[mpv].scoreCP = cp;
                        pvs[mpv].isMate = isMate;
                        pvs[mpv].mateIn = mateVal;
                        pvs[mpv].pvUCI = pv;
                        if (depth > out.depth) out.depth = depth;
                    }
                }
            } else if (line.rfind("bestmove ", 0) == 0) {
                break;
            }
        }

        for (int mpv = 1; mpv <= 3; ++mpv) {
            if (pvs[mpv].pvUCI.empty()) continue;
            chess::Board tmp = b;
            PVLine pl;
            pl.depth = pvs[mpv].depth;
            pl.scoreCP = pvs[mpv].scoreCP;
            pl.scoreWhiteCP = (b.turn == chess::WHITE) ? pl.scoreCP : -pl.scoreCP;
            pl.isMate = pvs[mpv].isMate;
            pl.mateIn = (b.turn == chess::WHITE) ? pvs[mpv].mateIn : -pvs[mpv].mateIn;
            pl.firstUCI = pvs[mpv].pvUCI[0];

            std::string sanLine;
            int maxPlies = std::min<int>(6, (int)pvs[mpv].pvUCI.size());
            for (int k = 0; k < maxPlies; ++k) {
                chess::Move m = tmp.parseUCI(pvs[mpv].pvUCI[k]);
                if (m.isNull()) break;
                std::string s = tmp.moveToSAN(m);
                if (k == 0) {
                    pl.firstMove = m;
                    pl.firstSAN = s;
                }
                if (k > 0) sanLine += " ";
                sanLine += s;
                chess::UndoState u;
                tmp.makeMove(m, u);
            }
            if (pl.firstMove.isNull()) continue;
            pl.pvSAN = sanLine;
            out.lines.push_back(pl);

            chess::Engine::RankedMove rm;
            rm.move = pl.firstMove;
            rm.scoreCP = pl.scoreCP;
            rm.scoreWhiteCP = pl.scoreWhiteCP;
            rm.san = pl.firstSAN;
            out.ranked.push_back(rm);
        }
        return !out.lines.empty();
    }

private:
    void shutdownLocked() {
        if (hChildStdinWrite) {
            sendLineLocked("quit");
            CloseHandle(hChildStdinWrite);
            hChildStdinWrite = nullptr;
        }
        if (hChildStdoutRead) { CloseHandle(hChildStdoutRead); hChildStdoutRead = nullptr; }
        if (pi.hProcess) { WaitForSingleObject(pi.hProcess, 300); TerminateProcess(pi.hProcess, 0); CloseHandle(pi.hProcess); pi.hProcess = nullptr; }
        if (pi.hThread) { CloseHandle(pi.hThread); pi.hThread = nullptr; }
        available = false;
    }

    void sendLineLocked(const std::string& line) {
        if (!hChildStdinWrite) return;
        std::string s = line + "\n";
        DWORD written = 0;
        WriteFile(hChildStdinWrite, s.data(), (DWORD)s.size(), &written, nullptr);
    }

    bool readLineLocked(std::string& outLine, std::string& carry, DWORD timeoutMs) {
        DWORD start = GetTickCount();
        while (GetTickCount() - start < timeoutMs) {
            size_t nl = carry.find('\n');
            if (nl != std::string::npos) {
                outLine = carry.substr(0, nl);
                if (!outLine.empty() && outLine.back() == '\r') outLine.pop_back();
                carry.erase(0, nl + 1);
                return true;
            }
            DWORD avail = 0;
            if (!PeekNamedPipe(hChildStdoutRead, nullptr, 0, nullptr, &avail, nullptr)) return false;
            if (avail > 0) {
                char tmp[2048];
                DWORD got = 0;
                if (ReadFile(hChildStdoutRead, tmp, std::min<DWORD>(avail, sizeof(tmp)), &got, nullptr) && got > 0) {
                    carry.append(tmp, got);
                    continue;
                }
            }
            Sleep(6);
        }
        return false;
    }

    bool waitForLocked(const std::string& token, DWORD timeoutMs) {
        std::string carry, line;
        DWORD start = GetTickCount();
        while (GetTickCount() - start < timeoutMs) {
            if (readLineLocked(line, carry, 150)) {
                if (line.find(token) != std::string::npos) return true;
            }
        }
        return false;
    }
};

} // namespace uci
