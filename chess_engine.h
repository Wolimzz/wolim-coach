#pragma once
#include <vector>
#include <string>
#include <cstdint>
#include <algorithm>
#include <cmath>
#include <sstream>
#include <atomic>
#include <random>

namespace chess {

// Piece encoding: 0=empty, 1..6=white (P,N,B,R,Q,K), 7..12=black (p,n,b,r,q,k)
enum Piece : int {
    EMPTY = 0,
    WP = 1, WN = 2, WB = 3, WR = 4, WQ = 5, WK = 6,
    BP = 7, BN = 8, BB = 9, BR = 10, BQ = 11, BK = 12
};

enum Color : int { WHITE = 0, BLACK = 1 };

inline bool isWhite(int p) { return p >= WP && p <= WK; }
inline bool isBlack(int p) { return p >= BP && p <= BK; }
inline int pieceColor(int p) { return isWhite(p) ? WHITE : BLACK; }
inline int pieceType(int p) {
    if (p == EMPTY) return 0;
    return isWhite(p) ? p : (p - 6); // 1=P,2=N,3=B,4=R,5=Q,6=K
}
inline int makePiece(int color, int type) { return color == WHITE ? type : (type + 6); }

// Square indexing: sq = r * 8 + c, where r=0 is rank 8 (top), r=7 is rank 1 (bottom), c=0 is file 'a', c=7 is file 'h'
inline int sqIndex(int r, int c) { return r * 8 + c; }
inline int sqRow(int sq) { return sq / 8; }
inline int sqCol(int sq) { return sq % 8; }

inline std::string sqToStr(int sq) {
    std::string s;
    s += char('a' + sqCol(sq));
    s += char('8' - sqRow(sq));
    return s;
}

inline int strToSq(const std::string& s) {
    if (s.size() < 2) return -1;
    int c = s[0] - 'a';
    int r = '8' - s[1];
    if (c < 0 || c > 7 || r < 0 || r > 7) return -1;
    return sqIndex(r, c);
}

struct Move {
    uint8_t from = 0;
    uint8_t to = 0;
    uint8_t promo = 0;   // 0 or pieceType (2=N,3=B,4=R,5=Q)
    uint8_t flags = 0;   // 1=capture, 2=ep, 4=castle, 8=double push
    int score = 0;       // for move ordering

    bool operator==(const Move& o) const {
        return from == o.from && to == o.to && promo == o.promo;
    }
    bool isNull() const { return from == 0 && to == 0; }

    std::string toUCI() const {
        if (isNull()) return "";
        std::string s = sqToStr(from) + sqToStr(to);
        if (promo) {
            const char* pc = "  nbrq";
            s += pc[promo];
        }
        return s;
    }
};

struct UndoState {
    int captured = EMPTY;
    int castling = 0;
    int epSquare = -1;
    int halfmove = 0;
    int fullmove = 1;
};

struct Board {
    int sq[64]{};
    int turn = WHITE;
    int castling = 0xF; // bit 0: WK, 1: WQ, 2: BK, 3: BQ
    int epSquare = -1;
    int halfmove = 0;
    int fullmove = 1;

    Board() { reset(); }

    void reset() {
        for (int i = 0; i < 64; ++i) sq[i] = EMPTY;
        const int back[8] = {4, 2, 3, 5, 6, 3, 2, 4}; // R,N,B,Q,K,B,N,R
        for (int c = 0; c < 8; ++c) {
            sq[sqIndex(0, c)] = makePiece(BLACK, back[c]);
            sq[sqIndex(1, c)] = BP;
            sq[sqIndex(6, c)] = WP;
            sq[sqIndex(7, c)] = makePiece(WHITE, back[c]);
        }
        turn = WHITE;
        castling = 0xF;
        epSquare = -1;
        halfmove = 0;
        fullmove = 1;
    }

    std::string toFEN() const {
        static const char* pcs = " PNBRQKpnbrqk";
        std::string fen;
        for (int r = 0; r < 8; ++r) {
            int empty = 0;
            for (int c = 0; c < 8; ++c) {
                int p = sq[sqIndex(r, c)];
                if (p == EMPTY) empty++;
                else {
                    if (empty > 0) { fen += char('0' + empty); empty = 0; }
                    fen += pcs[p];
                }
            }
            if (empty > 0) fen += char('0' + empty);
            if (r < 7) fen += '/';
        }
        fen += (turn == WHITE) ? " w " : " b ";
        std::string cas;
        if (castling & 0x1) cas += 'K';
        if (castling & 0x2) cas += 'Q';
        if (castling & 0x4) cas += 'k';
        if (castling & 0x8) cas += 'q';
        fen += cas.empty() ? "-" : cas;
        fen += ' ';
        fen += (epSquare >= 0) ? sqToStr(epSquare) : "-";
        fen += ' ' + std::to_string(halfmove) + ' ' + std::to_string(fullmove);
        return fen;
    }

    int findKing(int color) const {
        int k = makePiece(color, 6);
        for (int i = 0; i < 64; ++i) if (sq[i] == k) return i;
        return -1;
    }

    bool isSquareAttacked(int target, int byColor) const {
        int r = sqRow(target), c = sqCol(target);

        // Pawns
        if (byColor == WHITE) {
            int pr = r + 1;
            if (pr < 8) {
                if (c - 1 >= 0 && sq[sqIndex(pr, c - 1)] == WP) return true;
                if (c + 1 < 8 && sq[sqIndex(pr, c + 1)] == WP) return true;
            }
        } else {
            int pr = r - 1;
            if (pr >= 0) {
                if (c - 1 >= 0 && sq[sqIndex(pr, c - 1)] == BP) return true;
                if (c + 1 < 8 && sq[sqIndex(pr, c + 1)] == BP) return true;
            }
        }

        // Knights
        static const int knR[8] = {-2,-2,-1,-1,1,1,2,2};
        static const int knC[8] = {-1,1,-2,2,-2,2,-1,1};
        int knight = makePiece(byColor, 2);
        for (int i = 0; i < 8; ++i) {
            int nr = r + knR[i], nc = c + knC[i];
            if (nr >= 0 && nr < 8 && nc >= 0 && nc < 8 && sq[sqIndex(nr, nc)] == knight)
                return true;
        }

        // King
        int king = makePiece(byColor, 6);
        for (int dr = -1; dr <= 1; ++dr) {
            for (int dc = -1; dc <= 1; ++dc) {
                if (dr == 0 && dc == 0) continue;
                int nr = r + dr, nc = c + dc;
                if (nr >= 0 && nr < 8 && nc >= 0 && nc < 8 && sq[sqIndex(nr, nc)] == king)
                    return true;
            }
        }

        // Bishops / Queens (diagonals)
        static const int bR[4] = {-1,-1,1,1};
        static const int bC[4] = {-1,1,-1,1};
        int bishop = makePiece(byColor, 3), queen = makePiece(byColor, 5);
        for (int d = 0; d < 4; ++d) {
            int nr = r + bR[d], nc = c + bC[d];
            while (nr >= 0 && nr < 8 && nc >= 0 && nc < 8) {
                int p = sq[sqIndex(nr, nc)];
                if (p != EMPTY) {
                    if (p == bishop || p == queen) return true;
                    break;
                }
                nr += bR[d]; nc += bC[d];
            }
        }

        // Rooks / Queens (orthogonals)
        static const int rR[4] = {-1,1,0,0};
        static const int rC[4] = {0,0,-1,1};
        int rook = makePiece(byColor, 4);
        for (int d = 0; d < 4; ++d) {
            int nr = r + rR[d], nc = c + rC[d];
            while (nr >= 0 && nr < 8 && nc >= 0 && nc < 8) {
                int p = sq[sqIndex(nr, nc)];
                if (p != EMPTY) {
                    if (p == rook || p == queen) return true;
                    break;
                }
                nr += rR[d]; nc += rC[d];
            }
        }
        return false;
    }

    bool inCheck(int color) const {
        int k = findKing(color);
        if (k < 0) return false;
        return isSquareAttacked(k, 1 - color);
    }

    void makeMove(const Move& m, UndoState& u) {
        u.castling = castling;
        u.epSquare = epSquare;
        u.halfmove = halfmove;
        u.fullmove = fullmove;
        u.captured = sq[m.to];

        int p = sq[m.from];
        int pt = pieceType(p);
        int col = turn;

        epSquare = -1;
        if (pt == 1 || (m.flags & 1)) halfmove = 0;
        else halfmove++;

        // En passant capture
        if (m.flags & 2) {
            int capSq = (col == WHITE) ? (m.to + 8) : (m.to - 8);
            u.captured = sq[capSq];
            sq[capSq] = EMPTY;
        }

        sq[m.to] = m.promo ? makePiece(col, m.promo) : p;
        sq[m.from] = EMPTY;

        // Double pawn push
        if (m.flags & 8) {
            epSquare = (m.from + m.to) / 2;
        }

        // Castling rook move
        if (m.flags & 4) {
            if (m.to == sqIndex(7, 6)) { sq[sqIndex(7, 5)] = sq[sqIndex(7, 7)]; sq[sqIndex(7, 7)] = EMPTY; }
            else if (m.to == sqIndex(7, 2)) { sq[sqIndex(7, 3)] = sq[sqIndex(7, 0)]; sq[sqIndex(7, 0)] = EMPTY; }
            else if (m.to == sqIndex(0, 6)) { sq[sqIndex(0, 5)] = sq[sqIndex(0, 7)]; sq[sqIndex(0, 7)] = EMPTY; }
            else if (m.to == sqIndex(0, 2)) { sq[sqIndex(0, 3)] = sq[sqIndex(0, 0)]; sq[sqIndex(0, 0)] = EMPTY; }
        }

        // Update castling rights
        if (m.from == sqIndex(7, 4) || m.to == sqIndex(7, 4)) castling &= ~0x3;
        if (m.from == sqIndex(7, 7) || m.to == sqIndex(7, 7)) castling &= ~0x1;
        if (m.from == sqIndex(7, 0) || m.to == sqIndex(7, 0)) castling &= ~0x2;
        if (m.from == sqIndex(0, 4) || m.to == sqIndex(0, 4)) castling &= ~0xC;
        if (m.from == sqIndex(0, 7) || m.to == sqIndex(0, 7)) castling &= ~0x4;
        if (m.from == sqIndex(0, 0) || m.to == sqIndex(0, 0)) castling &= ~0x8;

        if (turn == BLACK) fullmove++;
        turn = 1 - turn;
    }

    void unmakeMove(const Move& m, const UndoState& u) {
        turn = 1 - turn;
        int col = turn;
        int p = m.promo ? makePiece(col, 1) : sq[m.to];
        sq[m.from] = p;

        if (m.flags & 2) {
            sq[m.to] = EMPTY;
            int capSq = (col == WHITE) ? (m.to + 8) : (m.to - 8);
            sq[capSq] = u.captured;
        } else {
            sq[m.to] = u.captured;
        }

        if (m.flags & 4) {
            if (m.to == sqIndex(7, 6)) { sq[sqIndex(7, 7)] = sq[sqIndex(7, 5)]; sq[sqIndex(7, 5)] = EMPTY; }
            else if (m.to == sqIndex(7, 2)) { sq[sqIndex(7, 0)] = sq[sqIndex(7, 3)]; sq[sqIndex(7, 3)] = EMPTY; }
            else if (m.to == sqIndex(0, 6)) { sq[sqIndex(0, 7)] = sq[sqIndex(0, 5)]; sq[sqIndex(0, 5)] = EMPTY; }
            else if (m.to == sqIndex(0, 2)) { sq[sqIndex(0, 0)] = sq[sqIndex(0, 3)]; sq[sqIndex(0, 3)] = EMPTY; }
        }

        castling = u.castling;
        epSquare = u.epSquare;
        halfmove = u.halfmove;
        fullmove = u.fullmove;
    }

    void genPseudoLegal(std::vector<Move>& moves, bool capturesOnly = false) const {
        moves.clear();
        int col = turn;
        int opp = 1 - col;
        int dir = (col == WHITE) ? -1 : 1;
        int startRow = (col == WHITE) ? 6 : 1;
        int promoRow = (col == WHITE) ? 0 : 7;

        for (int from = 0; from < 64; ++from) {
            int p = sq[from];
            if (p == EMPTY || pieceColor(p) != col) continue;
            int pt = pieceType(p);
            int r = sqRow(from), c = sqCol(from);

            if (pt == 1) { // Pawn
                int nr = r + dir;
                if (nr >= 0 && nr < 8) {
                    // Forward 1
                    if (!capturesOnly && sq[sqIndex(nr, c)] == EMPTY) {
                        if (nr == promoRow) {
                            for (int pr : {5, 4, 3, 2})
                                moves.push_back({(uint8_t)from, (uint8_t)sqIndex(nr, c), (uint8_t)pr, 0});
                        } else {
                            moves.push_back({(uint8_t)from, (uint8_t)sqIndex(nr, c), 0, 0});
                            if (r == startRow) {
                                int nr2 = r + 2 * dir;
                                if (sq[sqIndex(nr2, c)] == EMPTY)
                                    moves.push_back({(uint8_t)from, (uint8_t)sqIndex(nr2, c), 0, 8});
                            }
                        }
                    }
                    // Captures
                    for (int dc : {-1, 1}) {
                        int nc = c + dc;
                        if (nc < 0 || nc > 7) continue;
                        int to = sqIndex(nr, nc);
                        if (sq[to] != EMPTY && pieceColor(sq[to]) == opp) {
                            if (nr == promoRow) {
                                for (int pr : {5, 4, 3, 2})
                                    moves.push_back({(uint8_t)from, (uint8_t)to, (uint8_t)pr, 1});
                            } else {
                                moves.push_back({(uint8_t)from, (uint8_t)to, 0, 1});
                            }
                        } else if (to == epSquare) {
                            moves.push_back({(uint8_t)from, (uint8_t)to, 0, 3});
                        }
                    }
                }
            } else if (pt == 2) { // Knight
                static const int knR[8] = {-2,-2,-1,-1,1,1,2,2};
                static const int knC[8] = {-1,1,-2,2,-2,2,-1,1};
                for (int i = 0; i < 8; ++i) {
                    int nr = r + knR[i], nc = c + knC[i];
                    if (nr < 0 || nr > 7 || nc < 0 || nc > 7) continue;
                    int to = sqIndex(nr, nc);
                    if (sq[to] == EMPTY) {
                        if (!capturesOnly) moves.push_back({(uint8_t)from, (uint8_t)to, 0, 0});
                    } else if (pieceColor(sq[to]) == opp) {
                        moves.push_back({(uint8_t)from, (uint8_t)to, 0, 1});
                    }
                }
            } else if (pt == 3 || pt == 4 || pt == 5) { // Sliders
                static const int dR[8] = {-1,-1,1,1,-1,1,0,0};
                static const int dC[8] = {-1,1,-1,1,0,0,-1,1};
                int s = (pt == 4) ? 4 : 0;
                int e = (pt == 3) ? 4 : 8;
                for (int d = s; d < e; ++d) {
                    int nr = r + dR[d], nc = c + dC[d];
                    while (nr >= 0 && nr < 8 && nc >= 0 && nc < 8) {
                        int to = sqIndex(nr, nc);
                        if (sq[to] == EMPTY) {
                            if (!capturesOnly) moves.push_back({(uint8_t)from, (uint8_t)to, 0, 0});
                        } else {
                            if (pieceColor(sq[to]) == opp)
                                moves.push_back({(uint8_t)from, (uint8_t)to, 0, 1});
                            break;
                        }
                        nr += dR[d]; nc += dC[d];
                    }
                }
            } else if (pt == 6) { // King
                for (int dr = -1; dr <= 1; ++dr) {
                    for (int dc = -1; dc <= 1; ++dc) {
                        if (dr == 0 && dc == 0) continue;
                        int nr = r + dr, nc = c + dc;
                        if (nr < 0 || nr > 7 || nc < 0 || nc > 7) continue;
                        int to = sqIndex(nr, nc);
                        if (sq[to] == EMPTY) {
                            if (!capturesOnly) moves.push_back({(uint8_t)from, (uint8_t)to, 0, 0});
                        } else if (pieceColor(sq[to]) == opp) {
                            moves.push_back({(uint8_t)from, (uint8_t)to, 0, 1});
                        }
                    }
                }
                if (!capturesOnly) {
                    if (col == WHITE && from == sqIndex(7, 4) && !isSquareAttacked(from, BLACK)) {
                        if ((castling & 0x1) && sq[sqIndex(7,5)] == EMPTY && sq[sqIndex(7,6)] == EMPTY &&
                            sq[sqIndex(7,7)] == WR &&
                            !isSquareAttacked(sqIndex(7,5), BLACK) && !isSquareAttacked(sqIndex(7,6), BLACK))
                            moves.push_back({(uint8_t)from, (uint8_t)sqIndex(7,6), 0, 4});
                        if ((castling & 0x2) && sq[sqIndex(7,3)] == EMPTY && sq[sqIndex(7,2)] == EMPTY &&
                            sq[sqIndex(7,1)] == EMPTY && sq[sqIndex(7,0)] == WR &&
                            !isSquareAttacked(sqIndex(7,3), BLACK) && !isSquareAttacked(sqIndex(7,2), BLACK))
                            moves.push_back({(uint8_t)from, (uint8_t)sqIndex(7,2), 0, 4});
                    } else if (col == BLACK && from == sqIndex(0, 4) && !isSquareAttacked(from, WHITE)) {
                        if ((castling & 0x4) && sq[sqIndex(0,5)] == EMPTY && sq[sqIndex(0,6)] == EMPTY &&
                            sq[sqIndex(0,7)] == BR &&
                            !isSquareAttacked(sqIndex(0,5), WHITE) && !isSquareAttacked(sqIndex(0,6), WHITE))
                            moves.push_back({(uint8_t)from, (uint8_t)sqIndex(0,6), 0, 4});
                        if ((castling & 0x8) && sq[sqIndex(0,3)] == EMPTY && sq[sqIndex(0,2)] == EMPTY &&
                            sq[sqIndex(0,1)] == EMPTY && sq[sqIndex(0,0)] == BR &&
                            !isSquareAttacked(sqIndex(0,3), WHITE) && !isSquareAttacked(sqIndex(0,2), WHITE))
                            moves.push_back({(uint8_t)from, (uint8_t)sqIndex(0,2), 0, 4});
                    }
                }
            }
        }
    }

    std::vector<Move> genLegal() {
        std::vector<Move> pseudo, legal;
        genPseudoLegal(pseudo, false);
        legal.reserve(pseudo.size());
        UndoState u;
        int col = turn;
        for (const auto& m : pseudo) {
            makeMove(m, u);
            if (!inCheck(col)) legal.push_back(m);
            unmakeMove(m, u);
        }
        return legal;
    }

    Move parseUCI(const std::string& uci) {
        if (uci.size() < 4) return {};
        int from = strToSq(uci.substr(0, 2));
        int to = strToSq(uci.substr(2, 2));
        int promo = 0;
        if (uci.size() >= 5) {
            char pc = uci[4];
            if (pc == 'q' || pc == 'Q') promo = 5;
            else if (pc == 'r' || pc == 'R') promo = 4;
            else if (pc == 'b' || pc == 'B') promo = 3;
            else if (pc == 'n' || pc == 'N') promo = 2;
        }
        for (const auto& m : genLegal()) {
            if (m.from == from && m.to == to && (promo == 0 || m.promo == promo))
                return m;
        }
        return {};
    }

    std::string moveToSAN(const Move& m) {
        if (m.isNull()) return "";
        if (m.flags & 4) return (sqCol(m.to) == 6) ? "O-O" : "O-O-O";
        int p = sq[m.from];
        int pt = pieceType(p);
        std::string s;
        if (pt == 1) {
            if (m.flags & 1) {
                s += char('a' + sqCol(m.from));
                s += 'x';
            }
        } else {
            const char* pc = "  NBRQK";
            s += pc[pt];
            // Disambiguation
            auto legal = genLegal();
            bool sameFile = false, sameRank = false, ambig = false;
            for (const auto& o : legal) {
                if (o.from == m.from || o.to != m.to) continue;
                if (sq[o.from] == p) {
                    ambig = true;
                    if (sqCol(o.from) == sqCol(m.from)) sameFile = true;
                    if (sqRow(o.from) == sqRow(m.from)) sameRank = true;
                }
            }
            if (ambig) {
                if (!sameFile) s += char('a' + sqCol(m.from));
                else if (!sameRank) s += char('8' - sqRow(m.from));
                else s += sqToStr(m.from);
            }
            if (m.flags & 1) s += 'x';
        }
        s += sqToStr(m.to);
        if (m.promo) {
            const char* pc = "  NBRQ";
            s += '=';
            s += pc[m.promo];
        }
        UndoState u;
        makeMove(m, u);
        bool chk = inCheck(turn);
        bool hasReply = !genLegal().empty();
        unmakeMove(m, u);
        if (chk) s += hasReply ? '+' : '#';
        return s;
    }
};

// Piece-square tables (from White's perspective, index 0 = a8, 63 = h1)
namespace eval {

constexpr int MAT[7] = {0, 100, 320, 330, 500, 900, 20000};

constexpr int PST_PAWN[64] = {
     0,  0,  0,  0,  0,  0,  0,  0,
    50, 50, 50, 50, 50, 50, 50, 50,
    10, 10, 20, 30, 30, 20, 10, 10,
     5,  5, 10, 27, 27, 10,  5,  5,
     0,  0,  0, 24, 24,  0,  0,  0,
     5, -5,-10,  0,  0,-10, -5,  5,
     5, 10, 10,-20,-20, 10, 10,  5,
     0,  0,  0,  0,  0,  0,  0,  0
};

constexpr int PST_KNIGHT[64] = {
   -50,-40,-30,-30,-30,-30,-40,-50,
   -40,-20,  0,  0,  0,  0,-20,-40,
   -30,  0, 10, 15, 15, 10,  0,-30,
   -30,  5, 15, 20, 20, 15,  5,-30,
   -30,  0, 15, 20, 20, 15,  0,-30,
   -30,  5, 10, 15, 15, 10,  5,-30,
   -40,-20,  0,  5,  5,  0,-20,-40,
   -50,-40,-30,-30,-30,-30,-40,-50
};

constexpr int PST_BISHOP[64] = {
   -20,-10,-10,-10,-10,-10,-10,-20,
   -10,  0,  0,  0,  0,  0,  0,-10,
   -10,  0,  5, 10, 10,  5,  0,-10,
   -10,  5,  5, 10, 10,  5,  5,-10,
   -10,  0, 10, 10, 10, 10,  0,-10,
   -10, 10, 10, 10, 10, 10, 10,-10,
   -10,  5,  0,  0,  0,  0,  5,-10,
   -20,-10,-10,-10,-10,-10,-10,-20
};

constexpr int PST_ROOK[64] = {
     0,  0,  0,  0,  0,  0,  0,  0,
     5, 10, 10, 10, 10, 10, 10,  5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
     0,  0,  0,  5,  5,  0,  0,  0
};

constexpr int PST_QUEEN[64] = {
   -20,-10,-10, -5, -5,-10,-10,-20,
   -10,  0,  0,  0,  0,  0,  0,-10,
   -10,  0,  5,  5,  5,  5,  0,-10,
    -5,  0,  5,  5,  5,  5,  0, -5,
     0,  0,  5,  5,  5,  5,  0, -5,
   -10,  5,  5,  5,  5,  5,  0,-10,
   -10,  0,  5,  0,  0,  0,  0,-10,
   -20,-10,-10, -5, -5,-10,-10,-20
};

constexpr int PST_KING_MID[64] = {
   -30,-40,-40,-50,-50,-40,-40,-30,
   -30,-40,-40,-50,-50,-40,-40,-30,
   -30,-40,-40,-50,-50,-40,-40,-30,
   -30,-40,-40,-50,-50,-40,-40,-30,
   -20,-30,-30,-40,-40,-30,-30,-20,
   -10,-20,-20,-20,-20,-20,-20,-10,
    20, 20,  0,  0,  0,  0, 20, 20,
    20, 30, 10,  0,  0, 10, 30, 20
};

constexpr int PST_KING_END[64] = {
   -50,-40,-30,-20,-20,-30,-40,-50,
   -30,-20,-10,  0,  0,-10,-20,-30,
   -30,-10, 20, 30, 30, 20,-10,-30,
   -30,-10, 30, 40, 40, 30,-10,-30,
   -30,-10, 30, 40, 40, 30,-10,-30,
   -30,-10, 20, 30, 30, 20,-10,-30,
   -30,-30,  0,  0,  0,  0,-30,-30,
   -50,-30,-30,-30,-30,-30,-30,-50
};

// Lightweight Wolimz Human Engine evaluation: tapered MG/EG, pawn structure,
// passed pawns, open files, king safety, development, mobility & hanging-piece sense.
inline int evaluate(const Board& b) {
    int mgScore = 0;
    int egScore = 0;
    int phase = 0; // max ~24 (N/B=1, R=2, Q=4)
    int wb = 0, bb = 0;
    int wPawnFiles[8]{}, bPawnFiles[8]{};
    int wMaxPawnRank[8]{}, bMinPawnRank[8]{};
    for (int f = 0; f < 8; ++f) { wMaxPawnRank[f] = -1; bMinPawnRank[f] = 8; }

    int wkSq = -1, bkSq = -1;

    for (int i = 0; i < 64; ++i) {
        int p = b.sq[i];
        if (p == EMPTY) continue;
        int pt = pieceType(p);
        bool w = isWhite(p);
        int idx = w ? i : (i ^ 56);
        int r = sqRow(i), c = sqCol(i);
        int val = MAT[pt];
        int mgVal = val, egVal = val;

        switch (pt) {
            case 1:
                mgVal += PST_PAWN[idx];
                egVal += PST_PAWN[idx] + (w ? (6 - r) * 4 : (r - 1) * 4);
                if (w) {
                    wPawnFiles[c]++;
                    if (r > wMaxPawnRank[c]) wMaxPawnRank[c] = r;
                } else {
                    bPawnFiles[c]++;
                    if (r < bMinPawnRank[c]) bMinPawnRank[c] = r;
                }
                break;
            case 2:
                mgVal += PST_KNIGHT[idx];
                egVal += PST_KNIGHT[idx] - 10;
                phase += 1;
                // Natural development penalty if still on starting rank in opening
                if (w && r == 7 && (c == 1 || c == 6)) mgVal -= 14;
                if (!w && r == 0 && (c == 1 || c == 6)) mgVal -= 14;
                break;
            case 3:
                mgVal += PST_BISHOP[idx];
                egVal += PST_BISHOP[idx] + 10;
                phase += 1;
                if (w) wb++; else bb++;
                if (w && r == 7 && (c == 2 || c == 5)) mgVal -= 12;
                if (!w && r == 0 && (c == 2 || c == 5)) mgVal -= 12;
                break;
            case 4:
                mgVal += PST_ROOK[idx];
                egVal += PST_ROOK[idx];
                phase += 2;
                break;
            case 5:
                mgVal += PST_QUEEN[idx];
                egVal += PST_QUEEN[idx];
                phase += 4;
                // Discourage overly early queen adventures in human play
                if (b.fullmove <= 6) {
                    if (w && r < 6) mgVal -= 18;
                    if (!w && r > 1) mgVal -= 18;
                }
                break;
            case 6:
                mgVal += PST_KING_MID[idx];
                egVal += PST_KING_END[idx];
                if (w) wkSq = i; else bkSq = i;
                break;
        }
        mgScore += w ? mgVal : -mgVal;
        egScore += w ? egVal : -egVal;
    }

    // Bishop pair
    if (wb >= 2) { mgScore += 28; egScore += 42; }
    if (bb >= 2) { mgScore -= 28; egScore -= 42; }

    // Pawn structure: doubled & isolated penalties + passed pawn bonuses
    static const int passBonus[8] = {0, 10, 18, 30, 50, 82, 130, 0};
    for (int f = 0; f < 8; ++f) {
        if (wPawnFiles[f] > 1) {
            int pen = (wPawnFiles[f] - 1) * 14;
            mgScore -= pen; egScore -= pen + 6;
        }
        if (bPawnFiles[f] > 1) {
            int pen = (bPawnFiles[f] - 1) * 14;
            mgScore += pen; egScore += pen + 6;
        }
        if (wPawnFiles[f] > 0) {
            bool iso = (f == 0 || wPawnFiles[f - 1] == 0) && (f == 7 || wPawnFiles[f + 1] == 0);
            if (iso) { mgScore -= 14; egScore -= 18; }
        }
        if (bPawnFiles[f] > 0) {
            bool iso = (f == 0 || bPawnFiles[f - 1] == 0) && (f == 7 || bPawnFiles[f + 1] == 0);
            if (iso) { mgScore += 14; egScore += 18; }
        }
    }

    // Passed pawns + Rook on open/semi-open files
    for (int i = 0; i < 64; ++i) {
        int p = b.sq[i];
        if (p == EMPTY) continue;
        int pt = pieceType(p);
        bool w = isWhite(p);
        int r = sqRow(i), c = sqCol(i);

        if (pt == 1) {
            bool passed = true;
            if (w) {
                for (int dc = -1; dc <= 1; ++dc) {
                    int nc = c + dc;
                    if (nc >= 0 && nc < 8 && bMinPawnRank[nc] < r) { passed = false; break; }
                }
                if (passed) {
                    int adv = 7 - r;
                    mgScore += passBonus[adv] / 2;
                    egScore += passBonus[adv];
                }
            } else {
                for (int dc = -1; dc <= 1; ++dc) {
                    int nc = c + dc;
                    if (nc >= 0 && nc < 8 && wMaxPawnRank[nc] > r) { passed = false; break; }
                }
                if (passed) {
                    int adv = r;
                    mgScore -= passBonus[adv] / 2;
                    egScore -= passBonus[adv];
                }
            }
        } else if (pt == 4) {
            if (w) {
                if (wPawnFiles[c] == 0) {
                    mgScore += (bPawnFiles[c] == 0) ? 22 : 11;
                    egScore += (bPawnFiles[c] == 0) ? 14 : 7;
                }
            } else {
                if (bPawnFiles[c] == 0) {
                    mgScore -= (wPawnFiles[c] == 0) ? 22 : 11;
                    egScore -= (wPawnFiles[c] == 0) ? 14 : 7;
                }
            }
        }
    }

    // King pawn shield (middlegame safety)
    if (wkSq >= 0) {
        int wr = sqRow(wkSq), wc = sqCol(wkSq);
        if (wr >= 6 && (wc >= 5 || wc <= 2)) {
            int sh = 0;
            for (int dc = -1; dc <= 1; ++dc) {
                int nc = wc + dc;
                if (nc < 0 || nc > 7) continue;
                if (b.sq[sqIndex(wr - 1, nc)] == WP) sh += 12;
                else if (wr - 2 >= 0 && b.sq[sqIndex(wr - 2, nc)] == WP) sh += 5;
            }
            mgScore += sh;
        }
    }
    if (bkSq >= 0) {
        int br = sqRow(bkSq), bc = sqCol(bkSq);
        if (br <= 1 && (bc >= 5 || bc <= 2)) {
            int sh = 0;
            for (int dc = -1; dc <= 1; ++dc) {
                int nc = bc + dc;
                if (nc < 0 || nc > 7) continue;
                if (b.sq[sqIndex(br + 1, nc)] == BP) sh += 12;
                else if (br + 2 < 8 && b.sq[sqIndex(br + 2, nc)] == BP) sh += 5;
            }
            mgScore -= sh;
        }
    }

    // Central square control bonus (e4, d4, e5, d5)
    static const int centerSq[4] = {27, 28, 35, 36};
    for (int sqc : centerSq) {
        if (b.isSquareAttacked(sqc, WHITE)) { mgScore += 6; }
        if (b.isSquareAttacked(sqc, BLACK)) { mgScore -= 6; }
    }

    // Tapered phase blend
    int mgPhase = std::min(phase, 24);
    int egPhase = 24 - mgPhase;
    int score = (mgScore * mgPhase + egScore * egPhase) / 24;
    return b.turn == WHITE ? score : -score;
}

} // namespace eval

struct SearchResult {
    Move bestMove;
    int scoreWhiteCP = 0; // relative to White
    int depth = 0;
    std::vector<std::string> pvSAN;
    bool isMate = false;
    int mateIn = 0;
};

class Engine {
public:
    std::atomic<bool> stopFlag{false};
    int nodes = 0;

    static void scoreMoves(const Board& b, std::vector<Move>& moves, const Move& ttMove) {
        for (auto& m : moves) {
            if (!ttMove.isNull() && m == ttMove) {
                m.score = 1000000;
            } else if (m.flags & 1) {
                int victim = (m.flags & 2) ? 1 : pieceType(b.sq[m.to]);
                int attacker = pieceType(b.sq[m.from]);
                m.score = 100000 + victim * 100 - attacker;
            } else if (m.promo) {
                m.score = 90000 + m.promo * 100;
            } else if (m.flags & 4) {
                m.score = 50000;
            } else {
                m.score = 0;
            }
        }
        std::sort(moves.begin(), moves.end(), [](const Move& a, const Move& b){ return a.score > b.score; });
    }

    int quiesce(Board& b, int alpha, int beta, int qply) {
        nodes++;
        if (stopFlag.load() || qply > 5) return eval::evaluate(b);

        int standPat = eval::evaluate(b);
        if (standPat >= beta) return beta;
        if (standPat > alpha) alpha = standPat;

        std::vector<Move> caps;
        b.genPseudoLegal(caps, true);
        Move none;
        scoreMoves(b, caps, none);

        UndoState u;
        int col = b.turn;
        for (const auto& m : caps) {
            b.makeMove(m, u);
            if (!b.inCheck(col)) {
                int score = -quiesce(b, -beta, -alpha, qply + 1);
                b.unmakeMove(m, u);
                if (stopFlag.load()) return 0;
                if (score >= beta) return beta;
                if (score > alpha) alpha = score;
            } else {
                b.unmakeMove(m, u);
            }
        }
        return alpha;
    }

    int negamax(Board& b, int depth, int alpha, int beta, int ply, std::vector<Move>& pvOut) {
        nodes++;
        if (stopFlag.load()) return 0;
        if (depth <= 0) {
            pvOut.clear();
            return quiesce(b, alpha, beta, 0);
        }

        std::vector<Move> pseudo;
        b.genPseudoLegal(pseudo, false);
        Move none;
        scoreMoves(b, pseudo, none);

        int legalCount = 0;
        int bestScore = -100000;
        UndoState u;
        int col = b.turn;
        std::vector<Move> childPV;

        for (const auto& m : pseudo) {
            b.makeMove(m, u);
            if (b.inCheck(col)) {
                b.unmakeMove(m, u);
                continue;
            }
            legalCount++;
            childPV.clear();
            int score = -negamax(b, depth - 1, -beta, -alpha, ply + 1, childPV);
            b.unmakeMove(m, u);

            if (stopFlag.load()) return 0;

            if (score > bestScore) {
                bestScore = score;
                pvOut.clear();
                pvOut.push_back(m);
                pvOut.insert(pvOut.end(), childPV.begin(), childPV.end());
            }
            if (score > alpha) alpha = score;
            if (alpha >= beta) break;
        }

        if (legalCount == 0) {
            pvOut.clear();
            if (b.inCheck(col)) return -50000 + ply;
            return 0; // stalemate
        }
        return bestScore;
    }

    SearchResult search(const Board& startBoard, int maxDepth = 4) {
        stopFlag.store(false);
        nodes = 0;
        SearchResult res;
        Board b = startBoard;

        auto legal = b.genLegal();
        if (legal.empty()) return res;

        Move bestMove = legal[0];
        int bestScore = 0;
        std::vector<Move> bestPV;

        for (int d = 1; d <= maxDepth; ++d) {
            std::vector<Move> pv;
            int score = -100000;
            int alpha = -100000, beta = 100000;
            scoreMoves(b, legal, bestMove);

            UndoState u;
            Move curBest = legal[0];
            std::vector<Move> curBestPV;

            for (const auto& m : legal) {
                std::vector<Move> childPV;
                b.makeMove(m, u);
                int sc = -negamax(b, d - 1, -beta, -alpha, 1, childPV);
                b.unmakeMove(m, u);

                if (stopFlag.load()) break;

                if (sc > score) {
                    score = sc;
                    curBest = m;
                    curBestPV.clear();
                    curBestPV.push_back(m);
                    curBestPV.insert(curBestPV.end(), childPV.begin(), childPV.end());
                }
                if (sc > alpha) alpha = sc;
            }

            if (stopFlag.load()) break;

            bestMove = curBest;
            bestScore = score;
            bestPV = curBestPV;
            res.depth = d;
            if (std::abs(bestScore) > 40000) break;
        }

        res.bestMove = bestMove;
        res.scoreWhiteCP = (startBoard.turn == WHITE) ? bestScore : -bestScore;
        if (std::abs(res.scoreWhiteCP) > 40000) {
            res.isMate = true;
            int dist = 50000 - std::abs(res.scoreWhiteCP);
            res.mateIn = (dist + 1) / 2;
            if (res.scoreWhiteCP < 0) res.mateIn = -res.mateIn;
        }

        // Convert PV to SAN
        Board pb = startBoard;
        UndoState u;
        for (size_t i = 0; i < bestPV.size() && i < 6; ++i) {
            res.pvSAN.push_back(pb.moveToSAN(bestPV[i]));
            pb.makeMove(bestPV[i], u);
        }
        return res;
    }

    struct RankedMove {
        Move move;
        int scoreCP = 0;      // side-to-move perspective
        int scoreWhiteCP = 0; // White perspective
        std::string san;
        std::vector<std::string> pvSAN;
    };

    // Material point calculation (P=1, N=3, B=3, R=5, Q=9)
    static void materialPoints(const Board& b, int& whitePts, int& blackPts) {
        static const int val[7] = {0, 1, 3, 3, 5, 9, 0};
        whitePts = 0;
        blackPts = 0;
        for (int i = 0; i < 64; ++i) {
            int p = b.sq[i];
            if (p == EMPTY) continue;
            if (isWhite(p)) whitePts += val[pieceType(p)];
            else blackPts += val[pieceType(p)];
        }
    }

    // Returns legal moves sorted best-to-worst with full PV continuations (for Wolimz Human Engine, MultiPV & move classification)
    std::vector<RankedMove> searchMulti(const Board& startBoard, int maxDepth = 4, int maxMoves = 10) {
        stopFlag.store(false);
        nodes = 0;
        std::vector<RankedMove> results;
        Board b = startBoard;
        auto legal = b.genLegal();
        if (legal.empty()) return results;

        struct RootEntry {
            int score = 0;
            int idx = 0;
            std::vector<Move> pv;
        };
        std::vector<RootEntry> order(legal.size());
        for (size_t i = 0; i < legal.size(); ++i) order[i] = {0, (int)i, {legal[i]}};

        for (int d = 1; d <= maxDepth; ++d) {
            UndoState u;
            std::vector<RootEntry> nextOrder;
            nextOrder.reserve(legal.size());
            for (const auto& item : order) {
                if (stopFlag.load()) break;
                const Move& m = legal[item.idx];
                std::vector<Move> childPV;
                b.makeMove(m, u);
                int sc = -negamax(b, d - 1, -100000, 100000, 1, childPV);
                b.unmakeMove(m, u);
                RootEntry re;
                re.score = sc;
                re.idx = item.idx;
                re.pv.push_back(m);
                re.pv.insert(re.pv.end(), childPV.begin(), childPV.end());
                nextOrder.push_back(std::move(re));
            }
            if (stopFlag.load()) break;
            std::sort(nextOrder.begin(), nextOrder.end(), [](const auto& a, const auto& b) {
                return a.score > b.score;
            });
            order = std::move(nextOrder);
        }

        int count = std::min<int>(maxMoves, (int)order.size());
        for (int i = 0; i < count; ++i) {
            const auto& entry = order[i];
            RankedMove rm;
            rm.move = legal[entry.idx];
            rm.scoreCP = entry.score;
            rm.scoreWhiteCP = (startBoard.turn == WHITE) ? entry.score : -entry.score;
            Board pb = startBoard;
            UndoState u;
            for (size_t k = 0; k < entry.pv.size() && k < 6; ++k) {
                std::string san = pb.moveToSAN(entry.pv[k]);
                if (k == 0) rm.san = san;
                rm.pvSAN.push_back(std::move(san));
                pb.makeMove(entry.pv[k], u);
            }
            if (rm.san.empty()) {
                Board tmp = startBoard;
                rm.san = tmp.moveToSAN(rm.move);
            }
            results.push_back(std::move(rm));
        }
        return results;
    }

    // Humanized move selector for Wolimz Engine (200 - 1800 Elo).
    // Prefers natural human moves (development, castling, center control, active captures, checks)
    // and applies complexity-aware softmax selection so mistakes feel genuinely human.
    static int pickHumanMoveIndex(const std::vector<RankedMove>& ranked, const Board& startBoard, int targetElo, std::mt19937& rng) {
        if (ranked.size() <= 1) return 0;
        int elo = std::clamp(targetElo, 200, 1800);
        int bestCP = ranked[0].scoreCP;

        // Realistic temperature curve from beginner (200) to strong club player (1800)
        double tNorm = double(elo - 200) / 1600.0; // 0.0 at 200, 1.0 at 1800
        double tempCP = 520.0 * std::pow(1.0 - tNorm, 1.85) + 24.0;

        // Detect sharp tactical positions (big gap between #1 and #2 move)
        int gap12 = (ranked.size() >= 2) ? std::max(0, bestCP - ranked[1].scoreCP) : 0;
        bool isSharp = (gap12 >= 120);
        if (isSharp && elo < 1600) {
            tempCP *= (1.45 - 0.35 * tNorm);
        }

        // Realistic human mistake / blunder frequency calibrated to Elo
        double blunderProb = (elo < 550)  ? 0.50
                           : (elo < 850)  ? 0.36
                           : (elo < 1150) ? 0.24
                           : (elo < 1450) ? 0.14
                           : (elo < 1700) ? 0.07
                                          : 0.03;
        std::uniform_real_distribution<double> u01(0.0, 1.0);

        int candN = std::min<int>(14, (int)ranked.size());
        if (u01(rng) < blunderProb && candN >= 3) {
            int maxDrop = (elo < 550) ? 950 : (elo < 850) ? 750 : (elo < 1150) ? 550 : (elo < 1450) ? 380 : 240;
            int minDrop = (elo < 900) ? 80 : 65;
            std::vector<int> pool;
            for (int i = 1; i < candN; ++i) {
                int loss = bestCP - ranked[i].scoreCP;
                if (loss >= minDrop && loss <= maxDrop) pool.push_back(i);
            }
            if (!pool.empty()) {
                std::uniform_int_distribution<int> pi(0, (int)pool.size() - 1);
                return pool[pi(rng)];
            }
        }

        // Softmax over top candidates with slight human-style bias
        std::vector<double> weights;
        weights.reserve(candN);
        double wSum = 0.0;
        int maxAllowedLoss = int(tempCP * 2.4 + 45.0);

        for (int i = 0; i < candN; ++i) {
            const auto& rm = ranked[i];
            int loss = std::max(0, bestCP - rm.scoreCP);
            if (i > 0 && loss > maxAllowedLoss) {
                weights.push_back(0.0);
                continue;
            }

            double humanBias = 0.0;
            if (std::abs(rm.scoreCP) < 35000) {
                int pt = pieceType(startBoard.sq[rm.move.from]);
                int toR = sqRow(rm.move.to), toC = sqCol(rm.move.to);
                int fromR = sqRow(rm.move.from);

                if (rm.move.flags & 4) humanBias += 26.0; // Castling
                if (startBoard.fullmove <= 10 && (pt == 2 || pt == 3)) {
                    int backRank = (startBoard.turn == WHITE) ? 7 : 0;
                    if (fromR == backRank) humanBias += 18.0; // Development
                }
                if (toR >= 3 && toR <= 4 && toC >= 2 && toC <= 5) humanBias += 9.0; // Center control
                if (rm.move.flags & 1) humanBias += (elo < 1100 ? 14.0 : 6.0); // Captures
                if (rm.san.find('+') != std::string::npos) humanBias += (elo < 1200 ? 16.0 : 8.0); // Checks
                if (startBoard.fullmove <= 6 && pt == 5) humanBias -= 14.0; // Avoid early Queen sortie
                if (startBoard.fullmove <= 12 && pt == 6 && !(rm.move.flags & 4)) humanBias -= 22.0; // Keep King safe
            }

            double effLoss = std::max(0.0, double(loss) - humanBias * (1.0 - 0.35 * tNorm));
            double w = std::exp(-effLoss / tempCP);
            weights.push_back(w);
            wSum += w;
        }

        if (wSum <= 0.0) return 0;
        std::uniform_real_distribution<double> dist(0.0, wSum);
        double r = dist(rng), acc = 0.0;
        for (int i = 0; i < candN; ++i) {
            acc += weights[i];
            if (r <= acc) return i;
        }
        return 0;
    }
};

} // namespace chess