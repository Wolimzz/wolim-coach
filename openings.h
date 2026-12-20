#pragma once
#include <vector>
#include <string>

namespace chess {

struct Opening {
    const wchar_t* name;
    const wchar_t* eco;
    const wchar_t* style;
    const wchar_t* tip;
    const char* lineSAN;
    std::vector<std::string> movesUCI;
};

inline std::vector<Opening> getTop10WhiteOpenings() {
    return {
        {
            L"İtalyan Açılışı (Italian Game)",
            L"C50",
            L"Klasik / Dengeli",
            L"Merkezi kontrol et, fili f7 karesine yönlendir ve hızlıca kısa rok yap.",
            "1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5 4. c3 Nf6 5. d3 d6 6. O-O",
            {"e2e4", "e7e5", "g1f3", "b8c6", "f1c4", "f8c5", "c2c3", "g8f6", "d2d3", "d7d6", "e1g1"}
        },
        {
            L"İspanyol Açılışı (Ruy Lopez)",
            L"C60",
            L"Stratejik / Derin",
            L"c6 atına baskı kurarak siyahın merkez kontrolünü zorlaştır. Uzun vadeli üstünlük hedeflenir.",
            "1. e4 e5 2. Nf3 Nc6 3. Bb5 a6 4. Ba4 Nf6 5. O-O Be7 6. Re1",
            {"e2e4", "e7e5", "g1f3", "b8c6", "f1b5", "a7a6", "b5a4", "g8f6", "e1g1", "f8e7", "f1e1"}
        },
        {
            L"Vezir Gambiti (Queen's Gambit)",
            L"D06",
            L"Pozisyonel / Güçlü",
            L"c4 piyonuyla d5 piyonunu merkezden uzaklaştır. Siyah kabul ederse kolay merkez hakimiyeti alırsın.",
            "1. d4 d5 2. c4 e6 3. Nc3 Nf6 4. Bg5 Be7 5. e3 O-O 6. Nf3",
            {"d2d4", "d7d5", "c2c4", "e7e6", "b1c3", "g8f6", "c1g5", "f8e7", "e2e3", "e8g8", "g1f3"}
        },
        {
            L"Londra Sistemi (London System)",
            L"D02",
            L"Sağlam / Yeni Başlayan Dostu",
            L"Piyon piramidini (d4-e3-c3) kur ve koyu kareli filini e3'ten önce f4'e çıkar.",
            "1. d4 d5 2. Bf4 Nf6 3. e3 c5 4. c3 Nc6 5. Nf3 e6 6. Nbd2",
            {"d2d4", "d7d5", "c1f4", "g8f6", "e2e3", "c7c5", "c2c3", "b8c6", "g1f3", "e7e6", "b1d2"}
        },
        {
            L"Sicilya Açık (Open Sicilian)",
            L"B20",
            L"Keskin / Hücum",
            L"d4 sürerek merkezi aç, taşlarını hızlı geliştir ve siyah şaha karşı aktif oyun kur.",
            "1. e4 c5 2. Nf3 d6 3. d4 cxd4 4. Nxd4 Nf6 5. Nc3 a6",
            {"e2e4", "c7c5", "g1f3", "d7d6", "d2d4", "c5d4", "f3d4", "g8f6", "b1c3", "a7a6"}
        },
        {
            L"Katalan Açılışı (Catalan)",
            L"E00",
            L"Baskılı / Modern",
            L"g2 fili uzun çaprazda siyahın vezir kanadına sürekli baskı uygular.",
            "1. d4 Nf6 2. c4 e6 3. g3 d5 4. Bg2 Be7 5. Nf3 O-O 6. O-O",
            {"d2d4", "g8f6", "c2c4", "e7e6", "g2g3", "d7d5", "f1g2", "f8e7", "g1f3", "e8g8", "e1g1"}
        },
        {
            L"İskoç Açılışı (Scotch Game)",
            L"C44",
            L"Açık / Taktiksel",
            L"Erken d4 ile merkezi parçala ve açık hatlarda taşlarını hızla oyuna sok.",
            "1. e4 e5 2. Nf3 Nc6 3. d4 exd4 4. Nxd4 Bc5 5. Be3 Qf6 6. c3",
            {"e2e4", "e7e5", "g1f3", "b8c6", "d2d4", "e5d4", "f3d4", "f8c5", "c1e3", "d8f6", "c2c3"}
        },
        {
            L"İngiliz Açılışı (English Opening)",
            L"A10",
            L"Esnek / Stratejik",
            L"d5 karesini c4 piyonuyla kontrol et, g2 filiyle çapraz baskı kur.",
            "1. c4 e5 2. Nc3 Nf6 3. Nf3 Nc6 4. g3 d5 5. cxd5 Nxd5",
            {"c2c4", "e7e5", "b1c3", "g8f6", "g1f3", "b8c6", "g2g3", "d7d5", "c4d5", "f6d5"}
        },
        {
            L"Réti Açılışı (Réti Opening)",
            L"A04",
            L"Hipermodern / Esnek",
            L"Merkezi piyonlar yerine taşlarla ve kanat gelişimiyle kontrol et.",
            "1. Nf3 d5 2. c4 d4 3. e3 c5 4. exd4 cxd4 5. d3 Nc6",
            {"g1f3", "d7d5", "c2c4", "d5d4", "e2e3", "c7c5", "e3d4", "c5d4", "d2d3", "b8c6"}
        },
        {
            L"Viyana Oyunu (Vienna Game)",
            L"C25",
            L"Tuzaklı / Agresif",
            L"Nc3 ile e4'ü koruyarak f4 sürüşüne veya Bc4 + Qh5 baskısına hazırlan.",
            "1. e4 e5 2. Nc3 Nf6 3. Bc4 Nxe4 4. Qh5 Nd6 5. Bb3 Nc6",
            {"e2e4", "e7e5", "b1c3", "g8f6", "f1c4", "f6e4", "d1h5", "e4d6", "c4b3", "b8c6"}
        }
    };
}

inline std::vector<Opening> getTop10BlackDefenses() {
    return {
        {
            L"Sicilya Savunması (Sicilian Defense)",
            L"B20",
            L"Keskin / Karşı Hücum",
            L"1.e4'e karşı asimetrik piyon yapısıyla merkezde karşı oyun ve kazanma şansı yaratır.",
            "1. e4 c5 2. Nf3 d6 3. d4 cxd4 4. Nxd4 Nf6 5. Nc3 a6",
            {"e2e4", "c7c5", "g1f3", "d7d6", "d2d4", "c5d4", "f3d4", "g8f6", "b1c3", "a7a6"}
        },
        {
            L"Fransız Savunması (French Defense)",
            L"C00",
            L"Sağlam / Kapalı",
            L"d5 sürüşünü e6 ile destekle; beyazın e4 merkezine c5 ile karşı baskı kur.",
            "1. e4 e6 2. d4 d5 3. Nc3 Nf6 4. e5 Nfd7 5. f4 c5",
            {"e2e4", "e7e6", "d2d4", "d7d5", "b1c3", "g8f6", "e4e5", "f6d7", "f2f4", "c7c5"}
        },
        {
            L"Caro-Kann Savunması",
            L"B10",
            L"Çok Sağlam / Pozisyonel",
            L"d5'i c6 ile hazırlayarak c8 filini içeride hapsetmeden dengeli bir oyun kur.",
            "1. e4 c6 2. d4 d5 3. Nc3 dxe4 4. Nxe4 Bf5 5. Ng3 Bg6",
            {"e2e4", "c7c6", "d2d4", "d7d5", "b1c3", "d5e4", "c3e4", "c8f5", "e4g3", "f5g6"}
        },
        {
            L"Şah Hint Savunması (King's Indian)",
            L"E60",
            L"Dinamik / Hücum",
            L"g7 filiyle uzun çaprazı kontrol et, kısa rok sonrası e5 veya c5 ile saldır.",
            "1. d4 Nf6 2. c4 g6 3. Nc3 Bg7 4. e4 d6 5. Nf3 O-O",
            {"d2d4", "g8f6", "c2c4", "g7g6", "b1c3", "f8g7", "e2e4", "d7d6", "g1f3", "e8g8"}
        },
        {
            L"Slav Savunması (Slav Defense)",
            L"D10",
            L"Kaya Gibi Sağlam",
            L"1.d4 d5 2.c4'e c6 ile destek vererek vezir filini oyuna rahatça sok.",
            "1. d4 d5 2. c4 c6 3. Nf3 Nf6 4. Nc3 dxc4 5. a4 Bf5",
            {"d2d4", "d7d5", "c2c4", "c7c6", "g1f3", "g8f6", "b1c3", "d5c4", "a2a4", "c8f5"}
        },
        {
            L"Vezir Gambiti Reddedilmiş (QGD)",
            L"D30",
            L"Klasik / Dengeli",
            L"Merkezdeki d5 piyonunu e6 ile koru, hızlı gelişim ve kısa rok öncelikli olsun.",
            "1. d4 d5 2. c4 e6 3. Nc3 Nf6 4. Bg5 Be7 5. e3 O-O",
            {"d2d4", "d7d5", "c2c4", "e7e6", "b1c3", "g8f6", "c1g5", "f8e7", "e2e3", "e8g8"}
        },
        {
            L"Nimzo-Hint Savunması",
            L"E20",
            L"Elit / Stratejik",
            L"Bb4 ile c3 atını açmaza al ve beyazın e4 sürüşünü taşlarla engelle.",
            "1. d4 Nf6 2. c4 e6 3. Nc3 Bb4 4. e3 O-O 5. Bd3 d5",
            {"d2d4", "g8f6", "c2c4", "e7e6", "b1c3", "f8b4", "e2e3", "e8g8", "f1d3", "d7d5"}
        },
        {
            L"İskandinav Savunması (Scandinavian)",
            L"B01",
            L"Pratik / Doğrudan",
            L"İlk hamlede merkezi açarak rakibin alışık olduğu açılış hatlarını boz.",
            "1. e4 d5 2. exd5 Qxd5 3. Nc3 Qa5 4. d4 Nf6 5. Nf3 c6",
            {"e2e4", "d7d5", "e4d5", "d8d5", "b1c3", "d5a5", "d2d4", "g8f6", "g1f3", "c7c6"}
        },
        {
            L"Pirc Savunması",
            L"B07",
            L"Esnek / Hipermodern",
            L"Beyazın merkez kurmasına izin ver, ardından Bg7 ve c5/e5 ile vur.",
            "1. e4 d6 2. d4 Nf6 3. Nc3 g6 4. Nf3 Bg7 5. Be2 O-O",
            {"e2e4", "d7d6", "d2d4", "g8f6", "b1c3", "g7g6", "g1f3", "f8g7", "f1e2", "e8g8"}
        },
        {
            L"Berlin Savunması (İspanyol'a Karşı)",
            L"C65",
            L"Usta İşi / Sağlam",
            L"Ruy Lopez'e karşı Nf6 ile e4 piyonuna hemen saldırıp eşitliğe git.",
            "1. e4 e5 2. Nf3 Nc6 3. Bb5 Nf6 4. O-O Nxe4 5. d4 Nd6",
            {"e2e4", "e7e5", "g1f3", "b8c6", "f1b5", "g8f6", "e1g1", "f6e4", "d2d4", "e4d6"}
        }
    };
}

// Returns next UCI move if current history matches the opening prefix, else ""
inline std::string getOpeningNextMove(const Opening& op, const std::vector<std::string>& historyUCI) {
    if (historyUCI.size() >= op.movesUCI.size()) return "";
    for (size_t i = 0; i < historyUCI.size(); ++i) {
        if (historyUCI[i] != op.movesUCI[i]) return "";
    }
    return op.movesUCI[historyUCI.size()];
}

inline bool isOnOpeningBook(const Opening& op, const std::vector<std::string>& historyUCI) {
    if (historyUCI.size() > op.movesUCI.size()) return false;
    for (size_t i = 0; i < historyUCI.size(); ++i) {
        if (historyUCI[i] != op.movesUCI[i]) return false;
    }
    return true;
}

} // namespace chess
