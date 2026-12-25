//! `pa-patch`: makes patches on the build PC and, with a patch appended to it, patches an installed copy when it is run.
//!
//! Run `PowerAnalyzer-<ver>-Windows-Patch.exe` (double-click): it finds the installed copy and asks. The running app may stay
//! open: it keeps its old code until it is started again.
//!   <patch> [--dir <install>] [--yes] [--force]      patch that copy (--dir: no search; --yes: no question)
//!   pa-patch apply <file> --dir <install> [--yes]    the same with a separate patch file
//!   pa-patch info <file>                             what a patch holds
//!   pa-patch make --base <dir> --new <dir> --version V --from V --platform P --commit C --key <file> [--notes-file F]
//!                 [--date D] [--runner <pa-patch>] --out <file>
//!   pa-patch sign --key <file> <file>                prints the signature of a file (app.json)
//!   pa-patch pubkey <key file>                       the public half of a key file, and whether this build trusts it (key backup check)
//!   pa-patch firmware --build B --main <bin> --display <bin> --key <file> --out <file.pafw>   a signed firmware file
//!   pa-patch keygen <file>                           a new private key, prints the public half
use pa_update::patch::PatchError;
use pa_update::patch::{self, Manifest};
use pa_update::sign;
use std::io::{BufRead, Write};
use std::path::{Path, PathBuf};
use std::process::{Command, ExitCode, Stdio};

fn exe_name() -> &'static str {
    if cfg!(windows) { "poweranalyzer.exe" } else { "poweranalyzer" }
}

fn opt(args: &[String], name: &str) -> Option<String> {
    args.iter().position(|a| a == name).and_then(|i| args.get(i + 1)).cloned()
}

fn need(args: &[String], name: &str) -> Result<String, PatchError> {
    opt(args, name).ok_or_else(|| format!("{name} is missing").into())
}

fn flag(args: &[String], name: &str) -> bool {
    args.iter().any(|a| a == name)
}

/// The app's exe under an install root.
fn exe_in(root: &Path) -> PathBuf {
    if cfg!(windows) { root.join(exe_name()) } else { root.join("bin").join(exe_name()) }
}

fn looks_installed(root: &Path) -> bool {
    exe_in(root).is_file() || root.join(exe_name()).is_file()
}

/// The version of the copy at `root`, from its own `poweranalyzer --version` (answered before any window opens): the
/// file on disk, not the running app.
fn installed_version(root: &Path) -> Option<String> {
    let bin = exe_in(root);
    let mut c = Command::new(&bin);
    c.arg("--version").stdin(Stdio::null()).stderr(Stdio::null());
    #[cfg(windows)]
    {
        use std::os::windows::process::CommandExt;
        c.creation_flags(0x0800_0000); // no console window
    }
    let out = c.output().ok()?;
    let text = String::from_utf8_lossy(&out.stdout);
    // "poweranalyzer 0.1.0"
    text.split_whitespace().find(|w| w.starts_with(|c: char| c.is_ascii_digit())).map(String::from)
}

/// Every installed copy this PC can name: beside the patch, running now, registered with Windows, the default places.
fn candidates(own: &Path) -> Vec<PathBuf> {
    let mut out: Vec<PathBuf> = vec![];
    let mut add = |p: PathBuf| {
        if looks_installed(&p) && !out.iter().any(|q| same_dir(q, &p)) {
            out.push(p);
        }
    };
    // a patch put inside an install means that install
    if let Some(d) = own.parent() {
        if looks_installed(d) {
            return vec![d.to_path_buf()];
        }
    }
    #[cfg(windows)]
    {
        use std::os::windows::process::CommandExt;
        const NO_WINDOW: u32 = 0x0800_0000;
        // the copy that is open right now is the one meant, then the one the shortcuts start (an install need not be registered)
        const FIND: &str = r#"[Console]::OutputEncoding=[Text.Encoding]::UTF8; Get-Process poweranalyzer -ErrorAction SilentlyContinue | ForEach-Object { $_.Path }; $w = New-Object -ComObject WScript.Shell; foreach ($p in @("$env:APPDATA\Microsoft\Windows\Start Menu\Programs\PowerAnalyzer.lnk", "$env:USERPROFILE\Desktop\PowerAnalyzer.lnk")) { if (Test-Path $p) { $w.CreateShortcut($p).TargetPath } }"#;
        if let Ok(o) = Command::new("powershell").args(["-NoProfile", "-NonInteractive", "-Command", FIND]).creation_flags(NO_WINDOW).stdin(Stdio::null()).stderr(Stdio::null()).output() {
            for l in String::from_utf8_lossy(&o.stdout).lines() {
                if let Some(d) = Path::new(l.trim().trim_start_matches('\u{feff}')).parent() {
                    add(d.to_path_buf());
                }
            }
        }
        for key in [r"HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\PowerAnalyzer", r"HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\PowerAnalyzer"] {
            if let Ok(o) = Command::new("reg").args(["query", key, "/v", "UninstallString"]).creation_flags(NO_WINDOW).stdin(Stdio::null()).stderr(Stdio::null()).output() {
                for l in String::from_utf8_lossy(&o.stdout).lines() {
                    if let Some((_, v)) = l.split_once("REG_SZ") {
                        let v = v.trim().trim_matches('"');
                        if let Some(d) = Path::new(v).parent() {
                            add(d.to_path_buf());
                        }
                    }
                }
            }
        }
        if let Ok(l) = std::env::var("LOCALAPPDATA") {
            add(Path::new(&l).join("PowerAnalyzer"));
        }
        if let Ok(l) = std::env::var("ProgramFiles") {
            add(Path::new(&l).join("PowerAnalyzer"));
        }
    }
    #[cfg(not(windows))]
    add(PathBuf::from("/usr"));
    out
}

fn same_dir(a: &Path, b: &Path) -> bool {
    match (a.canonicalize(), b.canonicalize()) {
        (Ok(x), Ok(y)) => x == y,
        _ => a == b,
    }
}

fn ask(q: &str) -> String {
    print!("{q}");
    let _ = std::io::stdout().flush();
    let mut s = String::new();
    let _ = std::io::stdin().lock().read_line(&mut s);
    s.trim().to_string()
}

fn describe(m: &Manifest) {
    println!("PowerAnalyzer patch {} (built {}, {})", m.version, m.date, m.commit);
    let size: u64 = m.files.iter().map(|f| f.size).sum();
    println!("{} files, {:.1} MB once unpacked{}. Applies to version {} or newer.", m.files.len(), size as f64 / 1e6, if m.remove.is_empty() { String::new() } else { format!(", {} removed", m.remove.len()) }, m.min_from);
    if !m.notes.trim().is_empty() {
        println!("\nWhat changed:");
        for l in m.notes.lines() {
            println!("  {l}");
        }
    }
    println!();
}

/// Tell Windows' "Installed apps" list the new version, when this copy is the registered one.
fn update_registry(root: &Path, version: &str) {
    #[cfg(windows)]
    {
        use std::os::windows::process::CommandExt;
        const NO_WINDOW: u32 = 0x0800_0000;
        let key = r"HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\PowerAnalyzer";
        let Ok(o) = Command::new("reg").args(["query", key, "/v", "UninstallString"]).creation_flags(NO_WINDOW).stdin(Stdio::null()).stderr(Stdio::null()).output() else { return };
        let text = String::from_utf8_lossy(&o.stdout).to_string();
        let mine = text.lines().filter_map(|l| l.split_once("REG_SZ")).any(|(_, v)| Path::new(v.trim().trim_matches('"')).parent().is_some_and(|d| same_dir(d, root)));
        if mine {
            let _ = Command::new("reg").args(["add", key, "/v", "DisplayVersion", "/t", "REG_SZ", "/d", version, "/f"]).creation_flags(NO_WINDOW).stdin(Stdio::null()).stdout(Stdio::null()).stderr(Stdio::null()).status();
        }
    }
    #[cfg(not(windows))]
    let _ = (root, version);
}

fn run_patch(file: &Path, args: &[String]) -> Result<(), PatchError> {
    let force = flag(args, "--force");
    let yes = flag(args, "--yes");
    let m = patch::read(file, sign::PUBLIC_KEY)?;
    describe(&m);
    let root = match opt(args, "--dir") {
        Some(d) => PathBuf::from(d),
        None => {
            let own = std::env::current_exe().unwrap_or_else(|_| file.to_path_buf());
            let found = candidates(&own);
            match found.len() {
                0 if yes => return Err("no installed copy found: name it with --dir".into()),
                0 => {
                    let d = ask("No installed copy found. The folder that holds PowerAnalyzer (empty to stop): ");
                    if d.is_empty() {
                        return Err("nothing was changed".into());
                    }
                    PathBuf::from(d.trim_matches('"'))
                }
                1 => found[0].clone(),
                _ if yes => return Err(format!("{} installed copies found: name one with --dir", found.len()).into()),
                _ => {
                    println!("More than one installed copy:");
                    for (i, d) in found.iter().enumerate() {
                        println!("  {}  {}  (version {})", i + 1, d.display(), installed_version(d).unwrap_or_else(|| "unknown".into()));
                    }
                    let n: usize = ask("Which one? ").parse().map_err(|_| "nothing was changed".to_string())?;
                    found.get(n.wrapping_sub(1)).cloned().ok_or("nothing was changed")?
                }
            }
        }
    };
    if !looks_installed(&root) {
        return Err(format!("{} does not hold PowerAnalyzer ({} is not there)", root.display(), exe_name()).into());
    }
    // an update cut off earlier is put back first, so the version read next is true
    let rec = patch::recover(&root);
    if let Some(v) = rec.rolled_back {
        println!("An earlier patch to {v} was cut off: its changes were put back.");
    }
    if let Some(n) = rec.not_put_back {
        return Err(format!(
            "An earlier patch to {} was cut off, and these files could not be put back yet: {}. Close PowerAnalyzer and run this again, or install the full setup of {}.",
            n.version,
            n.files.join(", "),
            n.from
        ).into());
    }
    let installed = installed_version(&root);
    let platform = patch::platform_of(&exe_in(&root));
    println!("Installed copy: {} (version {})", root.display(), installed.as_deref().unwrap_or("unknown"));
    let from = match installed {
        Some(v) => v,
        None if force => m.min_from.clone(),
        None => return Err("the installed version can't be read (poweranalyzer.exe does not answer --version): use --force, or the full setup".into()),
    };
    if !force {
        if let Some(why) = patch::refusal(&m, &platform, &from) {
            return Err(format!("{why}. Nothing was changed").into());
        }
    }
    if !yes {
        let a = ask(&format!("Patch this copy from {from} to {}? [Y/n] ", m.version));
        if a.to_lowercase().starts_with('n') {
            return Err("nothing was changed".into());
        }
    }
    let mut last = 0;
    let show = |d: u64, t: u64| {
        let pct = (d * 100).checked_div(t).unwrap_or(100);
        if pct >= last + 10 {
            last = pct;
            println!("  checking {pct} %");
        }
    };
    let a = if force { patch::apply_forced(file, &root, &from, sign::PUBLIC_KEY, show)? } else { patch::apply_on(file, &root, &platform, &from, sign::PUBLIC_KEY, show)? };
    update_registry(&root, &m.version);
    // the proof: what the installed files themselves now say
    let now = installed_version(&root).unwrap_or_else(|| "unknown".into());
    println!("\nDone: {} files replaced or added, {} removed, {} already up to date. The copy now says version {now}.", a.changed, a.removed, a.unchanged);
    println!("If PowerAnalyzer is open, close it and start it again to use the new version.");
    Ok(())
}

fn make(args: &[String]) -> Result<(), PatchError> {
    let key = read_key(&need(args, "--key")?).map_err(|e| format!("the signing key: {e}"))?;
    let notes = match opt(args, "--notes-file") {
        Some(f) => std::fs::read_to_string(f).map_err(|e| e.to_string())?,
        None => opt(args, "--notes").unwrap_or_default(),
    };
    let meta = patch::Meta { version: need(args, "--version")?, commit: need(args, "--commit")?, date: need(args, "--date")?, notes, platform: need(args, "--platform")?, min_from: need(args, "--from")? };
    let runner = opt(args, "--runner").map(PathBuf::from);
    let out = PathBuf::from(need(args, "--out")?);
    let m = patch::make(Path::new(&need(args, "--base")?), Path::new(&need(args, "--new")?), &meta, key.trim(), runner.as_deref(), &out)?;
    let unpacked: u64 = m.files.iter().map(|f| f.size).sum();
    let packed = std::fs::metadata(&out).map(|x| x.len()).unwrap_or(0);
    println!("{}: {} files changed ({:.1} MB unpacked), {} removed, file {:.1} MB", out.display(), m.files.len(), unpacked as f64 / 1e6, m.remove.len(), packed as f64 / 1e6);
    // a patch we can't read back with the public key in this program is no patch
    patch::read(&out, &sign::public_of(key.trim())?)?;
    Ok(())
}

/// Write a new file only its owner can read (Linux, macOS: mode 0600, and a folder it creates is 0700). Never over a
/// file or through a link that is already there.
fn write_new_private(path: &Path, text: &str) -> std::io::Result<()> {
    if let Some(d) = path.parent().filter(|d| !d.as_os_str().is_empty()) {
        let mut b = std::fs::DirBuilder::new();
        b.recursive(true);
        #[cfg(unix)]
        std::os::unix::fs::DirBuilderExt::mode(&mut b, 0o700);
        b.create(d)?;
    }
    let mut o = std::fs::OpenOptions::new();
    o.write(true).create_new(true);
    #[cfg(unix)]
    std::os::unix::fs::OpenOptionsExt::mode(&mut o, 0o600);
    let mut f = o.open(path)?;
    f.write_all(text.as_bytes())?;
    f.sync_all()
}

/// A signing key file, with a warning when other accounts can read it (Linux, macOS).
fn read_key(path: &str) -> Result<String, PatchError> {
    #[cfg(unix)]
    if let Ok(m) = std::fs::metadata(path) {
        use std::os::unix::fs::PermissionsExt;
        if m.permissions().mode() & 0o077 != 0 {
            eprintln!("Warning: other accounts can read the signing key {path}. Run: chmod 600 {path}");
        }
    }
    std::fs::read_to_string(path).map_err(|e| format!("{path}: {e}").into())
}

fn main_inner(args: &[String]) -> Result<bool, PatchError> {
    let own = std::env::current_exe().map_err(|e| e.to_string())?;
    match args.first().map(String::as_str) {
        Some("firmware") => {
            let bin = |n: &str| -> Result<Vec<u8>, PatchError> { let p = need(args, n)?; std::fs::read(&p).map_err(|e| format!("{p}: {e}").into()) };
            let key = read_key(&need(args, "--key")?)?;
            let out = need(args, "--out")?;
            let f = pa_update::fwfile::make(&need(args, "--build")?, &bin("--main")?, &bin("--display")?, key.trim(), Path::new(&out))?;
            println!("{out}: firmware {}, {} images", f.build, f.images.len());
        }
        Some("keygen") => {
            let path = args.get(1).ok_or("keygen <file>")?;
            if Path::new(path).exists() {
                return Err(format!("{path} exists: a new key would make every older copy refuse new patches").into());
            }
            let (private, public) = sign::generate()?;
            write_new_private(Path::new(path), &private).map_err(|e| {
                if e.kind() == std::io::ErrorKind::AlreadyExists {
                    format!("{path} exists: a new key would make every older copy refuse new patches")
                } else {
                    format!("{path}: {e}")
                }
            })?;
            println!("{public}");
        }
        Some("pubkey") => {
            // the public half of a key file, and whether this build trusts it: the check of a key backup
            let key = read_key(args.get(1).ok_or("pubkey <key file>")?)?;
            let public = sign::public_of(key.trim())?;
            let trusted = sign::PUBLIC_KEY.split(',').any(|k| k.trim() == public);
            println!("{public}");
            println!("{}", if trusted { "trusted by this build" } else { "NOT trusted by this build: copies of it refuse what this key signs" });
        }
        Some("sign") => {
            let key = read_key(&need(args, "--key")?)?;
            let file = args.last().ok_or("sign --key <key> <file>")?;
            println!("{}", sign::sign(&std::fs::read(file).map_err(|e| e.to_string())?, key.trim())?);
        }
        Some("make") => make(args)?,
        Some("info") => {
            let file = args.get(1).ok_or("info <file>")?;
            let m = patch::read(Path::new(file), sign::PUBLIC_KEY)?;
            describe(&m);
            for f in &m.files {
                println!("  {} {}", f.sha256, f.path);
            }
            for f in &m.remove {
                println!("  removed {f}");
            }
        }
        Some("apply") => {
            let file = args.get(1).ok_or("apply <file>")?.clone();
            run_patch(Path::new(&file), &args[2..])?;
            return Ok(false);
        }
        _ => {
            // a patch run by itself: the zip is this very file
            if patch::read(&own, sign::PUBLIC_KEY).is_err() {
                println!("pa-patch: this copy carries no patch. See `pa-patch apply <file> --dir <install>`.");
                return Ok(false);
            }
            let interactive = !flag(args, "--yes");
            run_patch(&own, args)?;
            return Ok(interactive);
        }
    }
    Ok(false)
}

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let double_clicked = args.is_empty();
    let result = main_inner(&args);
    let code = match &result {
        Ok(_) => ExitCode::SUCCESS,
        Err(e) => {
            eprintln!("\nPatch not installed: {e}");
            ExitCode::FAILURE
        }
    };
    // a double-click opened this console window: keep it open until the words are read
    if double_clicked && cfg!(windows) {
        ask("\nPress Enter to close this window.");
    }
    code
}
