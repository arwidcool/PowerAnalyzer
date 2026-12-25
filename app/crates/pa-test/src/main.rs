//! The same commands as the app's program, small, for tests and machines without the app.
fn main() {
    let args: Vec<String> = std::env::args().collect();
    std::process::exit(pa_test::cli(&args).unwrap_or_else(pa_test::usage));
}
