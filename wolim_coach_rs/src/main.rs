#![windows_subsystem = "windows"]

use slint::{Color, ModelRc, SharedString, VecModel};
use std::io::{BufRead, BufReader, Write};
use std::path::PathBuf;
use std::process::{Child, Command, Stdio};
use std::rc::Rc;
use std::sync::{Arc, Mutex};

slint::include_modules!();

#[cfg(target_os = "windows")]
mod win {
    use windows_sys::Win32::Foundation::HWND;
    use windows_sys::Win32::UI::WindowsAndMessaging::{
        GetForegroundWindow, SetWindowDisplayAffinity, SetWindowPos, HWND_NOTOPMOST, HWND_TOPMOST,
        SWP_NOACTIVATE, SWP_NOMOVE, SWP_NOSIZE, WDA_EXCLUDEFROMCAPTURE, WDA_NONE,
    };

    pub fn apply_streamproof(enable: bool) {
        unsafe {
            let hwnd: HWND = GetForegroundWindow();
            if !hwnd.is_null() {
                SetWindowDisplayAffinity(hwnd, if enable { WDA_EXCLUDEFROMCAPTURE } else { WDA_NONE });
            }
        }
    }

    pub fn apply_topmost(enable: bool) {
        unsafe {
            let hwnd: HWND = GetForegroundWindow();
            if !hwnd.is_null() {
                SetWindowPos(
                    hwnd,
                    if enable { HWND_TOPMOST } else { HWND_NOTOPMOST },
                    0,
                    0,
                    0,
                    0,
                    SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE,
                );
            }
        }
    }
}

struct StockfishProcess {
    child: Option<Child>,
    exe_path: Option<PathBuf>,
}

impl StockfishProcess {
    fn find_exe() -> Option<PathBuf> {
        let exe_dir = std::env::current_exe().ok()?.parent()?.to_path_buf();
        let candidates = [
            exe_dir.join("engines").join("stockfish.exe"),
            exe_dir.join("engines").join("stockfish-windows-x86-64-universal.exe"),
            exe_dir.join("stockfish.exe"),
            exe_dir.join("stockfish-windows-x86-64-universal.exe"),
        ];
        candidates.into_iter().find(|p| p.is_file())
    }

    fn new() -> Self {
        let exe_path = Self::find_exe();
        let mut child = None;
        if let Some(ref p) = exe_path {
            if let Ok(mut c) = Command::new(p)
                .stdin(Stdio::piped())
                .stdout(Stdio::piped())
                .spawn()
            {
                if let Some(ref mut stdin) = c.stdin {
                    let _ = writeln!(stdin, "uci");
                    let _ = writeln!(stdin, "setoption name MultiPV value 3");
                    let _ = writeln!(stdin, "isready");
                    let _ = stdin.flush();
                }
                if let Some(stdout) = c.stdout.take() {
                    let mut reader = BufReader::new(stdout);
                    let mut line = String::new();
                    while reader.read_line(&mut line).unwrap_or(0) > 0 {
                        if line.trim() == "readyok" {
                            break;
                        }
                        line.clear();
                    }
                    c.stdout = Some(reader.into_inner());
                }
                child = Some(c);
            }
        }
        Self { child, exe_path }
    }

    fn is_available(&self) -> bool {
        self.child.is_some()
    }
}

impl Drop for StockfishProcess {
    fn drop(&mut self) {
        if let Some(ref mut c) = self.child {
            if let Some(ref mut stdin) = c.stdin {
                let _ = writeln!(stdin, "quit");
                let _ = stdin.flush();
            }
            let _ = c.kill();
        }
    }
}

fn piece_glyph(ch: char) -> (&'static str, bool) {
    match ch {
        'P' => ("♙", true),
        'N' => ("♘", true),
        'B' => ("♗", true),
        'R' => ("♖", true),
        'Q' => ("♕", true),
        'K' => ("♔", true),
        'p' => ("♟", false),
        'n' => ("♞", false),
        'b' => ("♝", false),
        'r' => ("♜", false),
        'q' => ("♛", false),
        'k' => ("♚", false),
        _ => ("", true),
    }
}

fn build_start_squares(selected: Option<usize>) -> Rc<VecModel<SquareData>> {
    let start: [char; 64] = [
        'r','n','b','q','k','b','n','r',
        'p','p','p','p','p','p','p','p',
        ' ',' ',' ',' ',' ',' ',' ',' ',
        ' ',' ',' ',' ',' ',' ',' ',' ',
        ' ',' ',' ',' ',' ',' ',' ',' ',
        ' ',' ',' ',' ',' ',' ',' ',' ',
        'P','P','P','P','P','P','P','P',
        'R','N','B','Q','K','B','N','R',
    ];
    let mut vec = Vec::with_capacity(64);
    for (idx, &ch) in start.iter().enumerate() {
        let row = (idx / 8) as i32;
        let col = (idx % 8) as i32;
        let (glyph, is_white) = piece_glyph(ch);
        vec.push(SquareData {
            index: idx as i32,
            row,
            col,
            is_light: (row + col) % 2 == 0,
            piece: SharedString::from(glyph),
            is_white_piece: is_white,
            selected: selected == Some(idx),
            last_move: false,
            hint: false,
            check: false,
            badge: SharedString::from(""),
            badge_color: Color::from_rgb_u8(59, 130, 246),
        });
    }
    Rc::new(VecModel::from(vec))
}

fn main() -> Result<(), slint::PlatformError> {
    let ui = MainWindow::new()?;
    let sf = Arc::new(Mutex::new(StockfishProcess::new()));
    let has_sf = sf.lock().map(|s| s.is_available()).unwrap_or(false);

    let initial_board = build_start_squares(None);
    ui.set_squares(ModelRc::from(initial_board.clone()));
    ui.set_pv_lines(ModelRc::from(Rc::new(VecModel::from(vec![
        PVItem { score: "+0.30".into(), positive: true, line: "e4 e5 Nf3 Nc6 Bb5".into() },
        PVItem { score: "+0.26".into(), positive: true, line: "d4 d5 c4 e6 Nc3".into() },
        PVItem { score: "+0.19".into(), positive: true, line: "Nf3 d5 d4 Nf6 c4".into() },
    ]))));
    ui.set_openings(ModelRc::from(Rc::new(VecModel::from(vec![
        OpeningItem { eco: "C50".into(), name: "İtalyan Açılışı".into(), style: "Klasik".into(), tip: "Merkezi kontrol et, hızlı rok yap.".into(), fav: true, w_pct: 39, d_pct: 32, b_pct: 29 },
        OpeningItem { eco: "C60".into(), name: "İspanyol Açılışı (Ruy Lopez)".into(), style: "Stratejik".into(), tip: "c6 atına baskı kur.".into(), fav: false, w_pct: 40, d_pct: 34, b_pct: 26 },
        OpeningItem { eco: "D06".into(), name: "Vezir Gambiti".into(), style: "Pozisyonel".into(), tip: "c4 ile d5 merkezine baskı.".into(), fav: false, w_pct: 41, d_pct: 35, b_pct: 24 },
        OpeningItem { eco: "D02".into(), name: "Londra Sistemi".into(), style: "Sağlam".into(), tip: "d4-e3-c3 piramidi ve Bf4.".into(), fav: false, w_pct: 38, d_pct: 33, b_pct: 29 },
    ]))));

    // Apply streamproof + topmost on Windows startup
    #[cfg(target_os = "windows")]
    {
        win::apply_streamproof(true);
        win::apply_topmost(true);
    }

    let ui_weak = ui.as_weak();
    ui.on_toggle_streamproof(move |enabled| {
        #[cfg(target_os = "windows")]
        win::apply_streamproof(enabled);
        if let Some(w) = ui_weak.upgrade() {
            w.set_streamproof(enabled);
            w.set_status_text(if enabled { "Streamproof aktif." } else { "Streamproof kapatıldı." }.into());
        }
    });

    let ui_weak = ui.as_weak();
    ui.on_toggle_topmost(move |enabled| {
        #[cfg(target_os = "windows")]
        win::apply_topmost(enabled);
        if let Some(w) = ui_weak.upgrade() {
            w.set_topmost(enabled);
        }
    });

    let ui_weak = ui.as_weak();
    ui.on_toggle_ai(move || {
        if let Some(w) = ui_weak.upgrade() {
            let next = !w.get_vs_ai();
            w.set_vs_ai(next);
            w.set_status_text(if next { "AI Modu aktif." } else { "AI Modu kapatıldı." }.into());
        }
    });

    let ui_weak = ui.as_weak();
    ui.on_apply_elo(move |raw| {
        if let Some(w) = ui_weak.upgrade() {
            let parsed = raw.trim().parse::<i32>().unwrap_or(1200).clamp(200, 3200);
            let use_sf = has_sf && parsed > 1800;
            w.set_target_elo(parsed);
            w.set_elo_input(parsed.to_string().into());
            w.set_use_stockfish_engine(use_sf);
            w.set_engine_label(if use_sf { "Stockfish UCI (1801–3200)" } else { "Wolimz Engine • Human" }.into());
            w.set_status_text(format!("Elo güncellendi: {}", parsed).into());
        }
    });

    let ui_weak = ui.as_weak();
    ui.on_square_clicked(move |idx| {
        if let Some(w) = ui_weak.upgrade() {
            w.set_squares(ModelRc::from(build_start_squares(Some(idx as usize))));
        }
    });

    let ui_weak = ui.as_weak();
    ui.on_reset_game(move || {
        if let Some(w) = ui_weak.upgrade() {
            w.set_squares(ModelRc::from(build_start_squares(None)));
            w.set_status_text("Oyun sıfırlandı.".into());
        }
    });

    let ui_weak = ui.as_weak();
    ui.on_clock_changed(move |idx| {
        if let Some(w) = ui_weak.upgrade() {
            w.set_clock_enabled(idx > 0);
            let txt = match idx {
                1 => "01:00",
                2 => "03:00",
                3 => "05:00",
                4 => "10:00",
                _ => "00:00",
            };
            w.set_white_clock(txt.into());
            w.set_black_clock(txt.into());
        }
    });

    ui.run()
}
