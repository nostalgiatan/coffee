"""Set CFJIT_LIB_DIR. Use --require-source or --require-prepared on enabled SDKs."""
import os
from pathlib import Path
import sys

import cfjit


def fails(code, fn, *args):
    try:
        fn(*args)
    except cfjit.JitError as err:
        assert err.code == code, err
        return
    raise AssertionError(f"{fn} accepted unsupported input")


def main():
    if "--require-source" in sys.argv:
        assert cfjit.has_source()
    if "--require-prepared" in sys.argv:
        assert cfjit.has_prepared()
    with cfjit.Context() as ctx:
        if cfjit.has_source():
            ctx.load_source("c def twice(x: int) -> int: return x * 2\n")
            fails(-101, ctx.load_source, b"?")
            assert ctx.call_i64("twice", -21) == -42
        else:
            fails(-8, ctx.load_source, b"?")
    if cfjit.has_source() and cfjit.caps() & cfjit.CAP_OWNER:
        with cfjit.Context.owner_new() as ctx:
            ctx.load_source(b"c def twice(x: int) -> int: return x * 2\n")
            assert ctx.call_i64("twice", 21) == 42
    if not cfjit.has_prepared():
        fails(-8, cfjit.Prepared, b"bad")
    else:
        fails(-1, cfjit.Prepared, b"bad")
        if "CFJIT_DEMAND_512" in os.environ:
            data = Path(os.environ["CFJIT_DEMAND_512"]).read_bytes()
            with cfjit.Context.owner_new() as a, cfjit.Context.owner_new() as b:
                with cfjit.Prepared(data) as image:
                    a.load_prepared(image)
                    b.load_prepared(image)
                image.close()
                fails(-1, b.load_prepared, image)
                assert a.call_i64("demand_entry_00000", -13) == -90
                assert b.call_i64("demand_entry_00511", -13) == 421
    print(f"PASS source={cfjit.has_source()} prepared={cfjit.has_prepared()}")


if __name__ == "__main__":
    main()
