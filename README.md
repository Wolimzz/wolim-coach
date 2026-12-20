# Wolim Coach (`by Wolimz`)

Modern, koyu temalı ve yayın korumalı (`WDA_EXCLUDEFROMCAPTURE` Streamproof) Windows satranç analiz ve AI'a karşı oyun uygulaması — tek çalıştırılabilir dosya: **`ChessCoach.exe`**.

## Özellikler

- **Çift Motor (Dual-Engine) Mimarisi**
  - **200–1800 Elo:** **Wolimz Engine • Human** (`chess_engine.h`) — insanlaştırılmış değerlendirme, Elo'ya göre ölçeklenen derinlik ve gerçekçi hata/blunder eğrileri.
  - **1801–3200 Elo:** **Stockfish UCI** (`engines\`) — otomatik algılama ve yüksek seviye analiz.
- **Oyun & Analiz Araçları**
  - Streamproof (OBS / ekran paylaşımında gizleme) varsayılan olarak açık
  - Üstte Tut (`HWND_TOPMOST`)
  - 11 farklı hamle kalite rozeti
  - Açılış & Savunma rehberi (arama, favoriler, WDL çubuğu)
  - Değerlendirme (Eval) grafiği ve **Hata Antrenmanı** (Mistake Trainer)
  - Kademeli **İpucu** ve **Tehdit** gösterimi
  - Zaman kontrolleri (`Süresiz`, `1+0`, `3+2`, `5+0`, `10+0`)
  - Tek tıkla güncelleme (`update.bat`)

## Kurulum (Hazır Setup)

Releases sekmesinden **`setup.exe`** dosyasını indirip çalıştırmanız yeterlidir. Seçtiğiniz klasöre `ChessCoach.exe`, `engines\stockfish-windows-x86-64-universal.exe` ve `update.bat` otomatik kurulur; isteğe bağlı olarak masaüstü kısayolu oluşturulur.

## Kaynak Koddan Derleme

```bash
g++ -std=c++17 -O2 -mwindows -static -Wall -Wextra -Wno-unused-parameter main.cpp -o ChessCoach.exe -lgdiplus -lgdi32 -luser32 -lcomctl32 -ldwmapi -lole32 -lshell32
```

### Stockfish Motoru

Stockfish Windows x86-64 çalıştırılabilir dosyasını `engines\` klasörü içine yerleştirin (ör. `engines\stockfish-windows-x86-64-universal.exe`). Uygulama ilk olarak `engines\` klasörünü tarar.
