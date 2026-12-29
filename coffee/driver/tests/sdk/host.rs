use cfjit::Context;
fn main() {
    let image = std::fs::read(std::env::args_os().nth(1).unwrap()).unwrap();
    let ctx = Context::new().unwrap();
    // The fixture is built here from the SDK test's own arithmetic source.
    unsafe {
        ctx.load(&image).unwrap();
        assert_eq!(ctx.call_i64("price", &[3, 250]).unwrap(), 750);
        assert!(ctx.call_i64("price", &[3]).is_err());
    }
}
